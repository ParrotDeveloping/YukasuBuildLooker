#include "scene.hpp"
#include <stdexcept>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <new>
#include <unordered_map>

namespace {

const float AO_LEVEL[4] = {0.52f, 0.68f, 0.84f, 1.0f};
// yüz f: 0:+x 1:-x 2:+y 3:-y 4:+z 5:-z
const int FDIR[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

inline uint32_t packColor(uint32_t rgb, float k, uint8_t a) {
    int r = std::min(255, (int)(((rgb >> 16) & 255) * k));
    int g = std::min(255, (int)(((rgb >> 8) & 255) * k));
    int b = std::min(255, (int)((rgb & 255) * k));
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

inline uint32_t hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

struct Mesher {
    const MeshJob& job;
    const Model& m;
    const ModelSet& s;
    const std::vector<int>& group;
    const int sMin, sMax;

    explicit Mesher(const MeshJob& j)
        : job(j), m(j.data->model), s(*j.set), group(j.data->cullGroup), sMin(j.sliceMin), sMax(j.sliceMax) {}

    uint16_t idAt(int x, int y, int z) const {
        if (x < 0 || y < sMin || z < 0 || x >= m.sx || y > sMax || z >= m.sz) return 0;
        return m.at(x, y, z);
    }
    bool solidAt(int x, int y, int z) const { return s.opaque[idAt(x, y, z)] != 0; }

    void emit(std::vector<Vtx>& out, int x, int y, int z, uint16_t id, float noise) const {
        const BlockModel& bm = s.models[id];
        // Komşuların gizlediği yönler (blok başına bir kez hesaplanır)
        unsigned hidden = 0;
        for (int f = 0; f < 6; f++) {
            uint16_t nid = idAt(x + FDIR[f][0], y + FDIR[f][1], z + FDIR[f][2]);
            if (!nid) continue;
            unsigned opp = 1u << (f ^ 1);
            if ((s.solidFaces[nid] & opp) || (bm.groupCull && group[nid] == group[id] && (s.fullFaces[nid] & opp)))
                hidden |= 1u << f;
        }
        if (s.needMask[id] && (s.needMask[id] & ~hidden) == 0) return;  // her yüzü kapalı
        for (const MQuad& q : bm.quads) {
            if (q.cull >= 0 && (hidden >> q.cull & 1)) continue;
            float light = q.shade * noise;
            Vtx v[4];
            int aov[4] = {3, 3, 3, 3};
            bool doAO = job.ao && q.ao && q.aoDir >= 0 && !bm.translucent;
            int u = 0, w = 0, bx = x, by = y, bz = z;
            if (doAO) {
                int a = q.aoDir >> 1;
                u = (a + 1) % 3; w = (a + 2) % 3;
                if (q.onBoundary) { bx += FDIR[q.aoDir][0]; by += FDIR[q.aoDir][1]; bz += FDIR[q.aoDir][2]; }
            }
            for (int c = 0; c < 4; c++) {
                if (doAO) {
                    int su = q.p[c][u] > 0.99f ? 1 : q.p[c][u] < 0.01f ? -1 : 0;
                    int sv = q.p[c][w] > 0.99f ? 1 : q.p[c][w] < 0.01f ? -1 : 0;
                    int d1[3] = {0, 0, 0}, d2[3] = {0, 0, 0};
                    d1[u] = su; d2[w] = sv;
                    bool s1 = su && solidAt(bx + d1[0], by + d1[1], bz + d1[2]);
                    bool s2 = sv && solidAt(bx + d2[0], by + d2[1], bz + d2[2]);
                    bool cr = su && sv && solidAt(bx + d1[0] + d2[0], by + d1[1] + d2[1], bz + d1[2] + d2[2]);
                    aov[c] = (s1 && s2) ? 0 : 3 - (int)s1 - (int)s2 - (int)cr;
                }
                // Konumlar mutlak: komşu parçaların köşeleri birebir aynı olur, arada çatlak kalmaz
                v[c].x = x + q.p[c][0]; v[c].y = y + q.p[c][1]; v[c].z = z + q.p[c][2];
                v[c].u = (int16_t)lrintf(q.uv[c][0] * Resources::ATLAS * UV_SCALE);
                v[c].v = (int16_t)lrintf(q.uv[c][1] * Resources::ATLAS * UV_SCALE);
                v[c].rgba = packColor(q.color, light * AO_LEVEL[aov[c]], q.alpha);
            }
            int o = aov[0] + aov[2] < aov[1] + aov[3] ? 1 : 0;
            for (int c = 0; c < 4; c++) out.push_back(v[(c + o) & 3]);
        }
    }
};

double msSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

std::shared_ptr<DocData> prepare(Model&& model) {
    auto d = std::make_shared<DocData>();
    d->model = std::move(model);
    const Model& m = d->model;
    std::unordered_map<std::string, int> groups;
    for (const std::string& st : m.palette) {
        BlockInfo bi = makeBlockInfo(st);
        d->cullGroup.push_back(groups.emplace(bi.baseName, (int)groups.size()).first->second);
        d->info.push_back(std::move(bi));
    }
    d->perId.assign(m.palette.size(), 0);
    d->ncx = (m.sx + CHUNK - 1) / CHUNK;
    d->ncy = (m.sy + CHUNK - 1) / CHUNK;
    d->ncz = (m.sz + CHUNK - 1) / CHUNK;
    d->chunkUsed.assign((size_t)d->ncx * d->ncy * d->ncz, 0);
    const uint16_t* p = m.cells.data();
    for (int y = 0; y < m.sy; y++)
        for (int z = 0; z < m.sz; z++) {
            uint8_t* used = &d->chunkUsed[((size_t)(y / CHUNK) * d->ncz + z / CHUNK) * d->ncx];
            for (int x = 0; x < m.sx; x++, p++) {
                d->perId[*p]++;
                if (*p) used[x / CHUNK] = 1;
            }
        }
    return d;
}

std::vector<Material> makeMaterials(const DocData& d, const ModelSet& s) {
    std::unordered_map<std::string, size_t> byName;
    std::vector<Material> out;
    for (size_t i = 1; i < d.perId.size(); i++) {
        if (!d.perId[i]) continue;
        const std::string& n = d.info[i].baseName;
        auto it = byName.find(n);
        if (it == byName.end()) {
            byName.emplace(n, out.size());
            out.push_back({n, d.perId[i], s.models[i].fromJar ? s.models[i].avgColor : d.info[i].color});
        } else out[it->second].count += d.perId[i];
    }
    std::sort(out.begin(), out.end(), [](const Material& a, const Material& b) {
        return a.count != b.count ? a.count > b.count : a.name < b.name;
    });
    return out;
}

} // namespace

void meshChunk(const MeshJob& job, MeshResult& out) {
    out.docId = job.docId; out.chunk = job.chunk; out.epoch = job.epoch; out.key = job.key;
    const DocData& d = *job.data;
    const Model& m = d.model;
    const ModelSet& s = *job.set;
    int cx = job.chunk % d.ncx, cz = job.chunk / d.ncx % d.ncz;
    int x0 = cx * CHUNK, x1 = std::min(m.sx, x0 + CHUNK), z0 = cz * CHUNK, z1 = std::min(m.sz, z0 + CHUNK);
    Mesher me(job);
    out.opaque.reserve(8192);
    for (int y = job.key.lo; y <= job.key.hi; y++)
        for (int z = z0; z < z1; z++) {
            const uint16_t* row = &m.cells[m.idx(0, y, z)];
            for (int x = x0; x < x1; x++) {
                uint16_t id = row[x];
                if (!id || s.models[id].quads.empty()) continue;
                float noise = s.models[id].fromJar ? 1.0f : 0.95f + (hash3(x, y, z) & 255) / 255.f * 0.08f;
                me.emit(s.models[id].translucent ? out.trans : out.opaque, x, y, z, id, noise);
            }
        }
}

// ---------------------------------------------------------------- MeshPool
void MeshPool::start(HWND wnd, UINT wakeMsg) {
    wnd_ = wnd; msg_ = wakeMsg;
    int n = std::max(1, std::min(8, (int)std::thread::hardware_concurrency() - 1));
    for (int i = 0; i < n; i++)
        threads_.emplace_back([this] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            run();
        });
}

void MeshPool::stop() {
    { std::lock_guard<std::mutex> lk(mtx_); quit_ = true; jobs_.clear(); }
    cv_.notify_all();
    for (auto& t : threads_) t.join();
    threads_.clear();
}

void MeshPool::push(std::vector<MeshJob>& jobs) {
    if (jobs.empty()) return;
    outstanding_ += (int)jobs.size();
    {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& j : jobs) jobs_.push_back(std::move(j));
    }
    cv_.notify_all();
}

std::vector<MeshJob> MeshPool::clearQueue() {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<MeshJob> out(std::make_move_iterator(jobs_.begin()), std::make_move_iterator(jobs_.end()));
    jobs_.clear();
    outstanding_ -= (int)out.size();
    return out;
}

void MeshPool::takeResults(std::deque<MeshResult>& out) {
    wakePending_ = false;
    std::lock_guard<std::mutex> lk(mtx_);
    outstanding_ -= (int)results_.size();
    for (auto& r : results_) out.push_back(std::move(r));
    results_.clear();
}

void MeshPool::run() {
    for (;;) {
        MeshJob job;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait(lk, [&] { return quit_ || !jobs_.empty(); });
            if (quit_) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        MeshResult r;
        try {
            meshChunk(job, r);
        } catch (const std::bad_alloc&) {  // bellek yetmezse parça boş kalır, program çökmez
            r.opaque = {}; r.trans = {};
        }
        job = MeshJob();
        { std::lock_guard<std::mutex> lk(mtx_); results_.push_back(std::move(r)); }
        if (!wakePending_.exchange(true)) PostMessageW(wnd_, msg_, 0, 0);
    }
}

// ---------------------------------------------------------------- Loader
void Loader::start(HWND wnd, UINT msg) {
    wnd_ = wnd; msg_ = msg;
    thread_ = std::thread([this] { run(); });
}

void Loader::stop() {
    { std::lock_guard<std::mutex> lk(mtx_); quit_ = true; jobs_.clear(); }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Loader::push(LoadJob job, bool front) {
    pending_++;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (front) jobs_.push_front(std::move(job));
        else jobs_.push_back(std::move(job));
    }
    cv_.notify_all();
}

void Loader::cancelDoc(int docId) {
    std::lock_guard<std::mutex> lk(mtx_);
    for (auto it = jobs_.begin(); it != jobs_.end();)
        if (it->type != LoadJob::OPEN_JAR && it->docId == docId) { it = jobs_.erase(it); pending_--; }
        else ++it;
}

void Loader::prioritize(int docId) {
    std::lock_guard<std::mutex> lk(mtx_);
    std::stable_partition(jobs_.begin(), jobs_.end(),
                          [&](const LoadJob& j) { return j.type == LoadJob::OPEN_JAR || j.docId == docId; });
}

bool Loader::take(LoadResult& out) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (results_.empty()) return false;
    out = std::move(results_.front());
    results_.pop_front();
    pending_--;
    return true;
}

void Loader::buildSet(const DocData& d, LoadResult& r) {
    auto set = std::make_shared<ModelSet>();
    {
        std::lock_guard<std::mutex> lk(resMtx);
        r.tag = tag();
        bool tex = (r.tag & 1) && res.isOpen();
        set->textured = tex;
        for (size_t i = 0; i < d.model.palette.size(); i++) {
            BlockModel bm = res.build(d.model.palette[i], d.info[i], tex);
            uint8_t need = 0;
            for (const MQuad& q : bm.quads) {
                if (q.cull < 0) { need = 0; break; }
                need |= (uint8_t)(1 << q.cull);
            }
            set->needMask.push_back(need);
            set->solidFaces.push_back(bm.solidFaces);
            set->fullFaces.push_back(bm.fullFaces);
            set->opaque.push_back(bm.solidFaces == 0x3F ? 1 : 0);
            set->models.push_back(std::move(bm));
        }
    }
    set->opaque[0] = set->solidFaces[0] = set->fullFaces[0] = 0;
    r.materials = makeMaterials(d, *set);
    r.set = set;
}

void Loader::run() {
    for (;;) {
        LoadJob job;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait(lk, [&] { return quit_ || !jobs_.empty(); });
            if (quit_) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        auto t0 = std::chrono::steady_clock::now();
        LoadResult r;
        r.type = job.type; r.docId = job.docId; r.user = job.user;
        try {
            if (job.type == LoadJob::OPEN_JAR) {
                std::lock_guard<std::mutex> lk(resMtx);
                for (const std::wstring& j : job.jars)
                    if (!j.empty() && res.open(j)) {
                        resVersion++;
                        r.ok = true; r.jarPath = j; r.jarVersion = res.versionName();
                        break;
                    }
            } else {
                if (job.type == LoadJob::LOAD_FILE) {
                    Model m = loadModelFile(job.path);
                    if (m.sx <= 0 || m.sy <= 0 || m.sz <= 0 || m.palette.empty()) throw std::runtime_error("Yapı boş");
                    r.data = prepare(std::move(m));
                } else r.data = job.data;
                buildSet(*r.data, r);
                r.ok = true;
            }
        } catch (const std::bad_alloc&) {
            r.ok = false; r.data.reset(); r.error = "Bellek yetersiz: yapı çok büyük.";
        } catch (const std::exception& e) {
            r.ok = false; r.data.reset(); r.error = e.what();
        }
        job = LoadJob();
        r.ms = msSince(t0);
        { std::lock_guard<std::mutex> lk(mtx_); results_.push_back(std::move(r)); }
        PostMessageW(wnd_, msg_, 0, 0);
    }
}
