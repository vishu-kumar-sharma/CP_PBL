#include <algorithm>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace std;

// ============================================================
//  DSU (Disjoint Set Union - path compression + union by rank)
// ============================================================
struct DSU {
    vector<int> p, rnk;

    DSU() {}
    DSU(int n) : p(n), rnk(n, 0) {
        for (int i = 0; i < n; i++) p[i] = i;
    }

    int find(int x) {
        if (p[x] != x) p[x] = find(p[x]);
        return p[x];
    }

    bool unite(int a, int b) {
        a = find(a); b = find(b);
        if (a == b) return false;
        if (rnk[a] < rnk[b]) swap(a, b);
        p[b] = a;
        if (rnk[a] == rnk[b]) rnk[a]++;
        return true;
    }

    bool same(int a, int b) { return find(a) == find(b); }
};

// ============================================================
//  ROAD NETWORK (adjacency list graph)
// ============================================================
struct Edge {
    int to, w, id;
    int dist, cost;
};

struct Junction {
    int id;
    double lat, lon;

    Junction() : id(-1), lat(0.0), lon(0.0) {}
    Junction(int id_, double lat_, double lon_) : id(id_), lat(lat_), lon(lon_) {}
};

struct RoadRecord {
    int u, v;
    int dist, cost, weight, id;
};

struct RoadNetwork {
    int n;
    vector<Junction> junctions;
    vector<vector<Edge> > adj;
    // {w, {u,v}} for Kruskal
    vector<pair<int, pair<int,int> > > edgeList;
    vector<pair<int,int> > edgeDC;
    vector<RoadRecord> roads;
    int edgeCtr;

    RoadNetwork() : n(0), edgeCtr(0) {}

    RoadNetwork(int nodes) : n(nodes), junctions(nodes), adj(nodes), edgeCtr(0) {
        for (int i = 0; i < nodes; i++) junctions[i] = Junction(i, 0.0, 0.0);
    }

    void setJunction(int id, double lat, double lon) {
        junctions[id] = Junction(id, lat, lon);
    }

    void addRoad(int u, int v, int dist, int cost) {
        int w  = dist + cost;
        int id = edgeCtr++;
        Edge e1 = {v, w, id, dist, cost};
        Edge e2 = {u, w, id, dist, cost};
        adj[u].push_back(e1);
        adj[v].push_back(e2);
        edgeList.push_back(make_pair(w, make_pair(u, v)));
        edgeDC.push_back(make_pair(dist, cost));
        RoadRecord record = {u, v, dist, cost, w, id};
        roads.push_back(record);
    }

    bool removeRoad(int u, int v) {
        if (u < 0 || v < 0 || u >= n || v >= n) return false;

        int removeId = -1;
        for (int i = 0; i < (int)adj[u].size(); i++) {
            if (adj[u][i].to == v) { removeId = adj[u][i].id; break; }
        }
        if (removeId == -1) return false;

        vector<Edge> tmp;
        for (int i = 0; i < (int)adj[u].size(); i++)
            if (adj[u][i].id != removeId) tmp.push_back(adj[u][i]);
        adj[u] = tmp;

        tmp.clear();
        for (int i = 0; i < (int)adj[v].size(); i++)
            if (adj[v][i].id != removeId) tmp.push_back(adj[v][i]);
        adj[v] = tmp;

        vector<pair<int,pair<int,int> > > el2;
        vector<pair<int,int> > dc2;
        vector<RoadRecord> roads2;
        for (int i = 0; i < (int)edgeList.size(); i++) {
            int a = edgeList[i].second.first;
            int b = edgeList[i].second.second;
            if (!((a==u&&b==v)||(a==v&&b==u))) {
                el2.push_back(edgeList[i]);
                dc2.push_back(edgeDC[i]);
            }
        }
        for (int i = 0; i < (int)roads.size(); i++) {
            if (roads[i].id != removeId) roads2.push_back(roads[i]);
        }
        edgeList = el2;
        edgeDC   = dc2;
        roads    = roads2;
        return true;
    }
};

// ============================================================
//  FUNCTION: BFS - reachability from a source
// ============================================================
vector<bool> bfs(const RoadNetwork &g, int src) {
    vector<bool> vis(g.n, false);
    queue<int> q;
    q.push(src);
    vis[src] = true;
    while (!q.empty()) {
        int u = q.front(); q.pop();
        for (int i = 0; i < (int)g.adj[u].size(); i++) {
            int v = g.adj[u][i].to;
            if (!vis[v]) { vis[v] = true; q.push(v); }
        }
    }
    return vis;
}

// ============================================================
//  FUNCTION: DFS - used internally for connectivity & Tarjan
// ============================================================
void dfsVisit(const RoadNetwork &g, int u, vector<bool> &vis) {
    vis[u] = true;
    for (int i = 0; i < (int)g.adj[u].size(); i++) {
        int v = g.adj[u][i].to;
        if (!vis[v]) dfsVisit(g, v, vis);
    }
}

bool isConnected(const RoadNetwork &g) {
    if (g.n == 0) return true;
    vector<bool> vis(g.n, false);
    dfsVisit(g, 0, vis);
    for (int i = 0; i < g.n; i++) if (!vis[i]) return false;
    return true;
}

// ============================================================
//  FUNCTION: Dijkstra shortest path
// ============================================================
struct DijkResult {
    vector<int> dist, prev;
};

DijkResult dijkstra(const RoadNetwork &g, int src, const vector<int> &cong) {
    const int INF = 1e9;
    DijkResult res;
    res.dist.assign(g.n, INF);
    res.prev.assign(g.n, -1);
    res.dist[src] = 0;

    // min-heap: {dist, node}
    priority_queue<pair<int,int>, vector<pair<int,int> >, greater<pair<int,int> > > pq;
    pq.push(make_pair(0, src));

    while (!pq.empty()) {
        int d = pq.top().first;
        int u = pq.top().second;
        pq.pop();
        if (d > res.dist[u]) continue;
        for (int i = 0; i < (int)g.adj[u].size(); i++) {
            int v  = g.adj[u][i].to;
            int ew = g.adj[u][i].w + (cong.empty() ? 0 : cong[v]);
            if (res.dist[u] + ew < res.dist[v]) {
                res.dist[v] = res.dist[u] + ew;
                res.prev[v] = u;
                pq.push(make_pair(res.dist[v], v));
            }
        }
    }
    return res;
}

vector<int> reconstructPath(const vector<int> &prev, int src, int dst) {
    vector<int> path;
    if (prev[dst] == -1 && dst != src) return path;
    for (int v = dst; v != -1; v = prev[v]) path.push_back(v);
    reverse(path.begin(), path.end());
    return path;
}

// ============================================================
//  FUNCTION: Tarjan - bridges + articulation points
// ============================================================
struct TarjanState {
    int timer_;
    vector<int>  disc, low;
    vector<bool> ap;
    set<pair<int,int> > bridges;
};

struct TarjanResult {
    vector<int> articulationPoints;
    vector<pair<int,int> > bridges;
};

void tarjanDFS(const RoadNetwork &g, int u, int parentEdgeId, TarjanState &st) {
    st.disc[u] = st.low[u] = st.timer_++;
    int children = 0;
    for (int i = 0; i < (int)g.adj[u].size(); i++) {
        int v   = g.adj[u][i].to;
        int eid = g.adj[u][i].id;
        if (st.disc[v] == -1) {
            children++;
            tarjanDFS(g, v, eid, st);
            st.low[u] = min(st.low[u], st.low[v]);
            if (parentEdgeId == -1 && children > 1) st.ap[u] = true;
            if (parentEdgeId != -1 && st.low[v] >= st.disc[u]) st.ap[u] = true;
            if (st.low[v] > st.disc[u])
                st.bridges.insert(make_pair(min(u,v), max(u,v)));
        } else if (eid != parentEdgeId) {
            st.low[u] = min(st.low[u], st.disc[v]);
        }
    }
}

TarjanResult runTarjan(const RoadNetwork &g) {
    TarjanState st;
    st.timer_ = 0;
    st.disc.assign(g.n, -1);
    st.low.assign(g.n, 0);
    st.ap.assign(g.n, false);

    for (int i = 0; i < g.n; i++)
        if (st.disc[i] == -1) tarjanDFS(g, i, -1, st);

    TarjanResult res;
    for (int i = 0; i < g.n; i++) {
        if (st.ap[i]) res.articulationPoints.push_back(i);
    }
    for (set<pair<int,int> >::iterator it = st.bridges.begin(); it != st.bridges.end(); ++it) {
        res.bridges.push_back(*it);
    }
    return res;
}

// ============================================================
//  FUNCTION: Kruskal MST
// ============================================================
struct MSTResult {
    int totalCost;
    vector<pair<int,int> > edges;
    bool connected;
};

MSTResult runKruskalMST(const RoadNetwork &g) {
    MSTResult res;
    res.totalCost = 0;
    res.connected = false;

    vector<pair<int,pair<int,int> > > edges = g.edgeList;
    sort(edges.begin(), edges.end());

    DSU dsu(g.n);
    for (int i = 0; i < (int)edges.size(); i++) {
        int w = edges[i].first;
        int u = edges[i].second.first;
        int v = edges[i].second.second;
        if (dsu.unite(u, v)) {
            res.totalCost += w;
            res.edges.push_back(make_pair(u, v));
        }
    }

    res.connected = (g.n == 0 || (int)res.edges.size() == g.n - 1);
    return res;
}

// ============================================================
//  TRAFFIC ANALYSIS (heap + prefix sum + sliding window)
// ============================================================
struct SlidingWindowResult {
    int left, right, totalCongestion;
};

struct TrafficEngine {
    int n;
    vector<int> congestion;
    priority_queue<pair<int,int> > roadTraffic; // {traffic count, road id}

    TrafficEngine() : n(0) {}
    TrafficEngine(int nodes) : n(nodes), congestion(nodes, 0) {}

    bool setCongestion(int junction, int value) {
        if (junction < 0 || junction >= n) return false;
        congestion[junction] = value;
        return true;
    }

    bool recordRoadTraffic(int roadId, int vehicleCount) {
        if (roadId < 0 || vehicleCount < 0) return false;
        roadTraffic.push(make_pair(vehicleCount, roadId));
        return true;
    }

    vector<pair<int,int> > topBusiestRoads(int k) const {
        vector<pair<int,int> > result; // {road id, traffic count}
        if (k <= 0) return result;

        priority_queue<pair<int,int> > pq = roadTraffic;
        while (k-- > 0 && !pq.empty()) {
            result.push_back(make_pair(pq.top().second, pq.top().first));
            pq.pop();
        }
        return result;
    }

    vector<int> prefixSums() const {
        vector<int> psum(n + 1, 0);
        for (int i = 0; i < n; i++) psum[i + 1] = psum[i] + congestion[i];
        return psum;
    }

    bool rangeQuery(int l, int r, int &total) const {
        if (l < 0 || r < 0 || l > r || r >= n) return false;
        vector<int> psum = prefixSums();
        total = psum[r + 1] - psum[l];
        return true;
    }

    vector<SlidingWindowResult> slidingWindowCongestion(int windowSize) const {
        vector<SlidingWindowResult> result;
        if (windowSize <= 0 || windowSize > n) return result;

        int cur = 0;
        for (int i = 0; i < windowSize; i++) cur += congestion[i];
        result.push_back({0, windowSize - 1, cur});

        for (int r = windowSize; r < n; r++) {
            cur += congestion[r];
            cur -= congestion[r - windowSize];
            result.push_back({r - windowSize + 1, r, cur});
        }
        return result;
    }
};

// ============================================================
//  INFRASTRUCTURE PLANNING (topological sort + binary search)
// ============================================================
struct ScheduleResult {
    bool acyclic;
    vector<int> order;
    vector<int> earliestStart;
    vector<int> earliestFinish;
    int criticalPathLength;
};

ScheduleResult buildInfrastructureSchedule(
    const vector<int> &duration,
    const vector<pair<int,int> > &dependencies
) {
    int m = (int)duration.size();
    vector<vector<int> > adj(m);
    vector<int> indeg(m, 0);

    for (int i = 0; i < (int)dependencies.size(); i++) {
        int before = dependencies[i].first;
        int after  = dependencies[i].second;
        if (before < 0 || after < 0 || before >= m || after >= m) continue;
        adj[before].push_back(after);
        indeg[after]++;
    }

    queue<int> q;
    for (int i = 0; i < m; i++) {
        if (indeg[i] == 0) q.push(i);
    }

    ScheduleResult res;
    res.acyclic = true;
    res.earliestStart.assign(m, 0);
    res.earliestFinish.assign(m, 0);
    res.criticalPathLength = 0;

    while (!q.empty()) {
        int u = q.front(); q.pop();
        res.order.push_back(u);
        res.earliestFinish[u] = res.earliestStart[u] + duration[u];
        res.criticalPathLength = max(res.criticalPathLength, res.earliestFinish[u]);

        for (int i = 0; i < (int)adj[u].size(); i++) {
            int v = adj[u][i];
            res.earliestStart[v] = max(res.earliestStart[v], res.earliestFinish[u]);
            indeg[v]--;
            if (indeg[v] == 0) q.push(v);
        }
    }

    if ((int)res.order.size() != m) {
        res.acyclic = false;
        res.criticalPathLength = -1;
    }
    return res;
}

bool canMeetDeadlineWithWorkers(
    const vector<int> &duration,
    const vector<pair<int,int> > &dependencies,
    int workers,
    int deadline
) {
    int m = (int)duration.size();
    if (m == 0) return deadline >= 0;
    if (workers <= 0 || deadline < 0) return false;

    vector<vector<int> > adj(m);
    vector<int> indeg(m, 0);
    for (int i = 0; i < (int)dependencies.size(); i++) {
        int before = dependencies[i].first;
        int after  = dependencies[i].second;
        if (before < 0 || after < 0 || before >= m || after >= m) continue;
        adj[before].push_back(after);
        indeg[after]++;
    }

    priority_queue<int, vector<int>, greater<int> > ready;
    for (int i = 0; i < m; i++) {
        if (indeg[i] == 0) ready.push(i);
    }

    priority_queue<pair<int,int>, vector<pair<int,int> >, greater<pair<int,int> > > running;
    int completed = 0;
    int time = 0;

    while (completed < m) {
        while (!ready.empty() && (int)running.size() < workers) {
            int u = ready.top(); ready.pop();
            running.push(make_pair(time + duration[u], u));
        }

        if (running.empty()) return false;

        time = running.top().first;
        if (time > deadline) return false;

        while (!running.empty() && running.top().first == time) {
            int u = running.top().second;
            running.pop();
            completed++;

            for (int i = 0; i < (int)adj[u].size(); i++) {
                int v = adj[u][i];
                indeg[v]--;
                if (indeg[v] == 0) ready.push(v);
            }
        }
    }

    return time <= deadline;
}

int minWorkersForDeadline(
    const vector<int> &duration,
    const vector<pair<int,int> > &dependencies,
    int deadline
) {
    int m = (int)duration.size();
    if (m == 0) return 0;
    if (!buildInfrastructureSchedule(duration, dependencies).acyclic) return -1;
    if (!canMeetDeadlineWithWorkers(duration, dependencies, m, deadline)) return -1;

    int lo = 1, hi = m, ans = m;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (canMeetDeadlineWithWorkers(duration, dependencies, mid, deadline)) {
            ans = mid;
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return ans;
}

// ============================================================
//  ROAD HIERARCHY & LCA (binary lifting)
// ============================================================
struct HierarchyEngine {
    int n, LOG;
    vector<vector<int> > tree;
    vector<vector<int> > up;
    vector<int> dep;
    bool built;

    HierarchyEngine() : n(0), LOG(1), built(false) {}

    HierarchyEngine(int nodes) : n(nodes), LOG(1), tree(nodes), dep(nodes, 0), built(false) {
        while ((1 << LOG) <= max(1, nodes)) LOG++;
        up.assign(LOG, vector<int>(nodes, 0));
    }

    bool addTreeEdge(int u, int v) {
        if (u < 0 || v < 0 || u >= n || v >= n) return false;
        tree[u].push_back(v);
        tree[v].push_back(u);
        built = false;
        return true;
    }

    void dfsBuild(int u, int p) {
        up[0][u] = p;
        for (int j = 1; j < LOG; j++) up[j][u] = up[j - 1][up[j - 1][u]];

        for (int i = 0; i < (int)tree[u].size(); i++) {
            int v = tree[u][i];
            if (v == p) continue;
            dep[v] = dep[u] + 1;
            dfsBuild(v, u);
        }
    }

    bool build(int root) {
        if (root < 0 || root >= n) return false;
        if (n == 0) return false;
        dep.assign(n, 0);
        dfsBuild(root, root);
        built = true;
        return true;
    }

    int lift(int u, int diff) const {
        for (int j = 0; j < LOG; j++) {
            if (diff & (1 << j)) u = up[j][u];
        }
        return u;
    }

    int lca(int u, int v) const {
        if (!built || u < 0 || v < 0 || u >= n || v >= n) return -1;
        if (dep[u] < dep[v]) swap(u, v);
        u = lift(u, dep[u] - dep[v]);
        if (u == v) return u;

        for (int j = LOG - 1; j >= 0; j--) {
            if (up[j][u] != up[j][v]) {
                u = up[j][u];
                v = up[j][v];
            }
        }
        return up[0][u];
    }
};

// ============================================================
//  RESOURCE & LAND MANAGEMENT (DSU land zones)
// ============================================================
struct ResourceManager {
    int n;
    DSU dsu;

    ResourceManager() : n(0), dsu(0) {}
    ResourceManager(int parcels) : n(parcels), dsu(parcels) {}

    bool mergeParcels(int a, int b) {
        if (a < 0 || b < 0 || a >= n || b >= n) return false;
        return dsu.unite(a, b);
    }

    bool sameZone(int a, int b) {
        if (a < 0 || b < 0 || a >= n || b >= n) return false;
        return dsu.same(a, b);
    }

    vector<vector<int> > zones() {
        map<int, vector<int> > grouped;
        for (int i = 0; i < n; i++) grouped[dsu.find(i)].push_back(i);

        vector<vector<int> > result;
        for (map<int, vector<int> >::iterator it = grouped.begin(); it != grouped.end(); ++it) {
            result.push_back(it->second);
        }
        return result;
    }
};

// ============================================================
//  TRAFFIC SIGNAL SECURITY MODULE (bit manipulation)
// ============================================================
struct SecurityModule {
    static int encodeSignal(int signal, int key) {
        return signal ^ key;
    }

    static int decodeSignal(int encodedSignal, int key) {
        return encodedSignal ^ key;
    }

    static int packSignal(int junctionId, int priority) {
        return (junctionId << 8) | (priority & 255);
    }

    static pair<int,int> unpackSignal(int packed) {
        return make_pair(packed >> 8, packed & 255);
    }

    static bool isBitSet(int value, int bit) {
        if (bit < 0 || bit >= 31) return false;
        return (value & (1 << bit)) != 0;
    }

    static int setBit(int value, int bit) {
        if (bit < 0 || bit >= 31) return value;
        return value | (1 << bit);
    }

    static int clearBit(int value, int bit) {
        if (bit < 0 || bit >= 31) return value;
        return value & ~(1 << bit);
    }

    static int toggleBit(int value, int bit) {
        if (bit < 0 || bit >= 31) return value;
        return value ^ (1 << bit);
    }
};

// ============================================================
//  FILE HANDLING
//  File format:
//    Line 1       : N
//    Next N lines : JunctionID Lat Lon
//    Next line    : M
//    Next M lines : u v dist cost
// ============================================================
bool saveNetwork(const RoadNetwork &g, const string &filename, string &err) {
    ofstream f(filename.c_str());
    if (!f.is_open()) {
        err = "Cannot open file for writing: " + filename;
        return false;
    }

    f << g.n << "\n";
    for (int i = 0; i < g.n; i++) {
        f << g.junctions[i].id << " "
          << fixed << setprecision(6) << g.junctions[i].lat << " "
          << fixed << setprecision(6) << g.junctions[i].lon << "\n";
    }
    f << g.roads.size() << "\n";
    for (int i = 0; i < (int)g.roads.size(); i++) {
        const RoadRecord &r = g.roads[i];
        f << r.u << " " << r.v << " " << r.dist << " " << r.cost << "\n";
    }
    return true;
}

bool loadNetwork(RoadNetwork &g, const string &filename, string &err) {
    ifstream f(filename.c_str());
    if (!f.is_open()) {
        err = "Cannot open network file: " + filename;
        return false;
    }

    int n;
    f >> n;
    if (!f || n < 0) {
        err = "Invalid file format: bad junction count.";
        return false;
    }

    RoadNetwork loaded(n);
    vector<bool> seen(n, false);

    for (int i = 0; i < n; i++) {
        int id;
        double lat, lon;
        f >> id >> lat >> lon;
        if (!f) {
            err = "Invalid file format: bad junction row at index " + to_string(i) + ".";
            return false;
        }
        if (id < 0 || id >= n) {
            err = "Invalid junction ID " + to_string(id) + "; expected range 0.." + to_string(n - 1) + ".";
            return false;
        }
        if (seen[id]) {
            err = "Duplicate junction ID " + to_string(id) + ".";
            return false;
        }
        seen[id] = true;
        loaded.setJunction(id, lat, lon);
    }

    int m;
    f >> m;
    if (!f || m < 0) {
        err = "Invalid file format: bad edge count.";
        return false;
    }

    for (int i = 0; i < m; i++) {
        int u, v, dist, cost;
        f >> u >> v >> dist >> cost;
        if (!f) {
            err = "Invalid file format: bad edge row at index " + to_string(i) + ".";
            return false;
        }
        if (u < 0 || v < 0 || u >= n || v >= n) {
            err = "Invalid edge endpoints on row " + to_string(i) + ".";
            return false;
        }
        if (dist <= 0 || cost <= 0) {
            err = "Invalid edge weights on row " + to_string(i) + "; dist and cost must be positive.";
            return false;
        }
        loaded.addRoad(u, v, dist, cost);
    }

    g = loaded;
    return true;
}

// ============================================================
//  JSON OUTPUT
// ============================================================
void writeJsonCoord(ostream &out, double value) {
    out << fixed << setprecision(6) << value;
}

void exportGraphJson(const RoadNetwork &g, ostream &out) {
    out << "{";

    out << "\"junctions\":[";
    for (int i = 0; i < g.n; i++) {
        if (i) out << ",";
        out << "{\"id\":" << g.junctions[i].id
            << ",\"lat\":";
        writeJsonCoord(out, g.junctions[i].lat);
        out << ",\"lon\":";
        writeJsonCoord(out, g.junctions[i].lon);
        out << "}";
    }
    out << "]";

    out << ",\"edges\":[";
    for (int i = 0; i < (int)g.roads.size(); i++) {
        if (i) out << ",";
        const RoadRecord &r = g.roads[i];
        out << "{\"u\":" << r.u
            << ",\"v\":" << r.v
            << ",\"dist\":" << r.dist
            << ",\"cost\":" << r.cost
            << ",\"weight\":" << r.weight
            << "}";
    }
    out << "]";

    out << "}\n";
}

void routeJson(const RoadNetwork &g, int src, int dst, const string &mode, ostream &out) {
    vector<int> congestion;
    if (mode == "emergency") {
        // Same default state as the original traffic engine: all junction congestion starts at 0.
        congestion.assign(g.n, 0);
    }

    DijkResult res = dijkstra(g, src, congestion);
    vector<int> path = reconstructPath(res.prev, src, dst);
    bool reachable = !path.empty();

    out << "{";
    out << "\"src\":" << src
        << ",\"dst\":" << dst
        << ",\"mode\":\"" << mode << "\""
        << ",\"reachable\":" << (reachable ? "true" : "false");
    if (!reachable) {
        out << ",\"error\":\"No path exists\"";
    }
    out
        << ",\"cost\":";
    if (reachable) out << res.dist[dst];
    else out << "null";

    out << ",\"path\":[";
    for (int i = 0; i < (int)path.size(); i++) {
        if (i) out << ",";
        out << path[i];
    }
    out << "]";

    out << ",\"coords\":[";
    for (int i = 0; i < (int)path.size(); i++) {
        if (i) out << ",";
        int id = path[i];
        out << "[";
        writeJsonCoord(out, g.junctions[id].lat);
        out << ",";
        writeJsonCoord(out, g.junctions[id].lon);
        out << "]";
    }
    out << "]";

    out << "}\n";
}

void mstJson(const RoadNetwork &g, ostream &out) {
    MSTResult res = runKruskalMST(g);

    out << "{\"total_cost\":" << res.totalCost
        << ",\"connected\":" << (res.connected ? "true" : "false")
        << ",\"edges\":[";
    for (int i = 0; i < (int)res.edges.size(); i++) {
        if (i) out << ",";
        out << "{\"u\":" << res.edges[i].first
            << ",\"v\":" << res.edges[i].second
            << "}";
    }
    out << "]}\n";
}

void criticalJson(const RoadNetwork &g, ostream &out) {
    TarjanResult res = runTarjan(g);

    out << "{\"bridges\":[";
    for (int i = 0; i < (int)res.bridges.size(); i++) {
        if (i) out << ",";
        out << "{\"u\":" << res.bridges[i].first
            << ",\"v\":" << res.bridges[i].second
            << "}";
    }
    out << "]}\n";
}

// ============================================================
//  CLI
// ============================================================
struct CliOptions {
    bool exportGraph;
    bool route;
    bool mst;
    bool critical;
    string networkFile;
    int src;
    int dst;
    string mode;

    CliOptions()
        : exportGraph(false), route(false), mst(false), critical(false), networkFile("city.txt"),
          src(numeric_limits<int>::min()), dst(numeric_limits<int>::min()),
          mode("normal") {}
};

bool parseInt(const string &s, int &value) {
    if (s.empty()) return false;
    size_t pos = 0;
    try {
        int parsed = stoi(s, &pos);
        if (pos != s.size()) return false;
        value = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

string usage() {
    return
        "Usage:\n"
        "  smart_network --export-graph --network city.txt\n"
        "  smart_network --route --src <id> --dst <id> --mode <normal|emergency> --network city.txt\n"
        "  smart_network --mst --network city.txt\n"
        "  smart_network --critical --network city.txt";
}

bool parseArgs(int argc, char **argv, CliOptions &opts, string &err) {
    for (int i = 1; i < argc; i++) {
        string arg = argv[i];
        if (arg == "--export-graph") {
            opts.exportGraph = true;
        } else if (arg == "--route") {
            opts.route = true;
        } else if (arg == "--mst") {
            opts.mst = true;
        } else if (arg == "--critical") {
            opts.critical = true;
        } else if (arg == "--network") {
            if (i + 1 >= argc) {
                err = "--network requires a file path.";
                return false;
            }
            opts.networkFile = argv[++i];
        } else if (arg == "--src") {
            if (i + 1 >= argc || !parseInt(argv[++i], opts.src)) {
                err = "--src requires an integer junction ID.";
                return false;
            }
        } else if (arg == "--dst") {
            if (i + 1 >= argc || !parseInt(argv[++i], opts.dst)) {
                err = "--dst requires an integer junction ID.";
                return false;
            }
        } else if (arg == "--mode") {
            if (i + 1 >= argc) {
                err = "--mode requires normal or emergency.";
                return false;
            }
            opts.mode = argv[++i];
        } else {
            err = "Unknown argument: " + arg;
            return false;
        }
    }

    int operationCount = (opts.exportGraph ? 1 : 0) + (opts.route ? 1 : 0)
                       + (opts.mst ? 1 : 0) + (opts.critical ? 1 : 0);
    if (operationCount != 1) {
        err = "Choose exactly one operation: --export-graph, --route, --mst, or --critical.";
        return false;
    }

    if (opts.route) {
        if (opts.src == numeric_limits<int>::min()) {
            err = "--route requires --src.";
            return false;
        }
        if (opts.dst == numeric_limits<int>::min()) {
            err = "--route requires --dst.";
            return false;
        }
        if (opts.mode != "normal" && opts.mode != "emergency") {
            err = "--mode must be normal or emergency.";
            return false;
        }
    }

    return true;
}

int main(int argc, char **argv) {
    ios::sync_with_stdio(false);
    cin.tie(NULL);

    CliOptions opts;
    string err;
    if (!parseArgs(argc, argv, opts, err)) {
        cerr << err << "\n" << usage() << "\n";
        return 2;
    }

    RoadNetwork network;
    if (!loadNetwork(network, opts.networkFile, err)) {
        cerr << err << "\n";
        return 1;
    }

    if (opts.exportGraph) {
        exportGraphJson(network, cout);
        return 0;
    }

    if (opts.mst) {
        mstJson(network, cout);
        return 0;
    }

    if (opts.critical) {
        criticalJson(network, cout);
        return 0;
    }

    if (opts.src < 0 || opts.dst < 0 || opts.src >= network.n || opts.dst >= network.n) {
        cout << "{\"error\":\"Source and destination must be valid junction IDs\""
             << ",\"src\":" << opts.src
             << ",\"dst\":" << opts.dst
             << ",\"mode\":\"" << opts.mode << "\""
             << ",\"reachable\":false"
             << ",\"cost\":null"
             << ",\"path\":[]"
             << ",\"coords\":[]}\n";
        return 0;
    }

    routeJson(network, opts.src, opts.dst, opts.mode, cout);
    return 0;
}
