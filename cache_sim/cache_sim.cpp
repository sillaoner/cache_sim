#include <string>
#include <vector>
#include <iostream>
#include <fstream>
#include <climits>
#include <cstdint>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cstdlib>
#include <ctime>
#include <set>
using namespace std;

static inline bool is_power_of_two(uint64_t x) {
    return x && ((x & (x - 1)) == 0);
}

static inline uint32_t log2_u64(uint64_t x) {
    if (x == 0) return 0;
    uint32_t result = 0;
    while (x >>= 1) {
        result++;
    }
    return result;
}

struct Config {
    uint64_t CACHE_SIZE = 0;
    uint64_t BLOCK_SIZE = 0;
    uint32_t ASSOCIATIVITY = 0;
    string REPLACEMENT_POLICY;
    string WRITE_POLICY;
    int WRITE_ALLOCATE = 1;  
};

struct TraceEntry {
    char type;
    uint32_t addr;
};

struct Block {
    bool valid = false;
    bool dirty = false;
    uint32_t tag = 0;
    uint64_t last_access_time = 0;
    uint64_t insertion_time = 0;
    uint32_t fifo_order = 0;
};

class CacheSim {
public:
    Config cfg;
    uint32_t OFFSET_BITS = 0;
    uint32_t INDEX_BITS = 0;
    uint32_t TAG_BITS = 0;
    uint64_t SET_COUNT = 0;
    uint64_t WAYS = 0;
    vector<vector<Block>> cacheSets;

    uint64_t total_loads = 0, total_stores = 0;
    uint64_t load_hits = 0, load_misses = 0;
    uint64_t store_hits = 0, store_misses = 0;
    uint64_t memory_reads = 0, memory_writes = 0;
    uint64_t time_counter = 0;

    
    uint64_t compulsory_misses = 0;
    uint64_t capacity_misses = 0;
    uint64_t conflict_misses = 0;
    set<uint32_t> accessed_blocks;  

    uint32_t fifo_counter = 0;

    CacheSim(const Config& c) : cfg(c) {
        srand(time(NULL));
        initialize();
    }

    void initialize() {
        if (cfg.ASSOCIATIVITY == 0) {
            WAYS = cfg.CACHE_SIZE / cfg.BLOCK_SIZE;
            SET_COUNT = 1;
        }
        else {
            WAYS = cfg.ASSOCIATIVITY;
            SET_COUNT = cfg.CACHE_SIZE / (cfg.BLOCK_SIZE * cfg.ASSOCIATIVITY);
        }

        OFFSET_BITS = (uint32_t)log2_u64(cfg.BLOCK_SIZE);
        INDEX_BITS = (uint32_t)((SET_COUNT > 0) ? log2_u64(SET_COUNT) : 0);
        TAG_BITS = 32 - (INDEX_BITS + OFFSET_BITS);

        cacheSets.assign(SET_COUNT, vector<Block>(WAYS));
    }

    void split_address(uint32_t addr, uint32_t& tag, uint32_t& index, uint32_t& offset) {
        offset = addr & ((1u << OFFSET_BITS) - 1);
        if (INDEX_BITS > 0) {
            index = (addr >> OFFSET_BITS) & ((1u << INDEX_BITS) - 1);
        }
        else {
            index = 0;
        }
        tag = addr >> (OFFSET_BITS + INDEX_BITS);
    }

    uint32_t get_block_address(uint32_t addr) {
        return addr >> OFFSET_BITS;
    }

    void access(TraceEntry te) {
        time_counter++;
        uint32_t tag, index, offset;
        split_address(te.addr, tag, index, offset);
        uint32_t block_addr = get_block_address(te.addr);

        int hit_way = -1;
        for (size_t w = 0; w < cacheSets[index].size(); ++w) {
            Block& b = cacheSets[index][w];
            if (b.valid && b.tag == tag) {
                hit_way = (int)w;
                break;
            }
        }

        if (te.type == 'R') total_loads++;
        else if (te.type == 'W') total_stores++;

        if (hit_way != -1) {
            
            Block& b = cacheSets[index][hit_way];
            b.last_access_time = time_counter;

            if (te.type == 'R') {
                load_hits++;
            }
            else {
                store_hits++;
                if (cfg.WRITE_POLICY == "WRITE_BACK") {
                    b.dirty = true;
                }
                else {
                    memory_writes++;
                }
            }
        }
        else {
            
            if (te.type == 'R') load_misses++;
            else store_misses++;

            classify_miss(block_addr, index);

            if (te.type == 'W' && cfg.WRITE_ALLOCATE == 0) {
                memory_writes++;
                return; 
            }

      
            memory_reads++;

            int empty_way = -1;
            for (size_t w = 0; w < cacheSets[index].size(); ++w) {
                if (!cacheSets[index][w].valid) {
                    empty_way = (int)w;
                    break;
                }
            }

            if (empty_way == -1) {
                
                int victim = choose_victim(index);
                Block& vb = cacheSets[index][victim];
                if (vb.dirty && cfg.WRITE_POLICY == "WRITE_BACK") {
                    memory_writes++;
                }
                empty_way = victim;
            }

            Block& nb = cacheSets[index][empty_way];
            nb.valid = true;
            nb.tag = tag;
            nb.last_access_time = time_counter;
            nb.insertion_time = time_counter;
            nb.fifo_order = fifo_counter++;
            nb.dirty = (te.type == 'W' && cfg.WRITE_POLICY == "WRITE_BACK");
        }
    }

    void classify_miss(uint32_t block_addr, uint32_t index) {
        if (accessed_blocks.find(block_addr) == accessed_blocks.end()) {
            compulsory_misses++;
            accessed_blocks.insert(block_addr);
            return;
        }
        bool set_full = true;
        for (size_t w = 0; w < cacheSets[index].size(); ++w) {
            if (!cacheSets[index][w].valid) {
                set_full = false;
                break;
            }
        }

        if (!set_full) {
            conflict_misses++;
        }
        else {
            if (cfg.ASSOCIATIVITY > 0) {
                conflict_misses++;
            }
            else {
                capacity_misses++;
            }
        }
    }

    int choose_victim(uint32_t index) {
        if (cfg.REPLACEMENT_POLICY == "LRU") {
            return choose_victim_lru(index);
        }
        else if (cfg.REPLACEMENT_POLICY == "FIFO") {
            return choose_victim_fifo(index);
        }
        else if (cfg.REPLACEMENT_POLICY == "RANDOM") {
            return choose_victim_random(index);
        }
        return 0;
    }

    int choose_victim_lru(uint32_t index) {
        int victim = 0;
        uint64_t min_time = ULLONG_MAX;
        for (size_t w = 0; w < cacheSets[index].size(); ++w) {
            if (!cacheSets[index][w].valid) return (int)w;
            if (cacheSets[index][w].last_access_time < min_time) {
                min_time = cacheSets[index][w].last_access_time;
                victim = (int)w;
            }
        }
        return victim;
    }

    int choose_victim_fifo(uint32_t index) {
        int victim = 0;
        uint32_t min_order = UINT_MAX;
        for (size_t w = 0; w < cacheSets[index].size(); ++w) {
            if (!cacheSets[index][w].valid) return (int)w;
            if (cacheSets[index][w].fifo_order < min_order) {
                min_order = cacheSets[index][w].fifo_order;
                victim = (int)w;
            }
        }
        return victim;
    }

    int choose_victim_random(uint32_t index) {
        vector<int> valid_ways;
        for (size_t w = 0; w < cacheSets[index].size(); ++w) {
            if (cacheSets[index][w].valid) {
                valid_ways.push_back((int)w);
            }
        }
        if (valid_ways.empty()) return 0;
        return valid_ways[rand() % valid_ways.size()];
    }

    void print_stats() {
        uint64_t total_accesses = total_loads + total_stores;
        uint64_t total_hits = load_hits + store_hits;
        uint64_t total_misses = load_misses + store_misses;

        double hit_rate = 0.0;
        if (total_accesses > 0) {
            hit_rate = (double)total_hits * 100.0 / total_accesses;
        }

        double miss_rate = 0.0;
        if (total_accesses > 0) {
            miss_rate = (double)total_misses / total_accesses;
        }

        double amat = 1.0 + miss_rate * 100.0;

        cout << "Total loads: " << total_loads << "\n";
        cout << "Total stores: " << total_stores << "\n";
        cout << "Load hits: " << load_hits << "\n";
        cout << "Load misses: " << load_misses << "\n";
        cout << "Store hits: " << store_hits << "\n";
        cout << "Store misses: " << store_misses << "\n";
        cout << fixed << setprecision(2);
        cout << "Total hit rate: " << hit_rate << "%\n";
        cout << "Compulsory misses: " << compulsory_misses << "\n";
        cout << "Capacity misses: " << capacity_misses << "\n";
        cout << "Conflict misses: " << conflict_misses << "\n";
        cout << "Memory reads: " << memory_reads << "\n";
        cout << "Memory writes: " << memory_writes << "\n";
        cout << "AMAT: " << amat << " cycles\n";
    }
};

bool parse_config_file(const string& filename, Config& cfg) {
    ifstream in(filename);
    if (!in) return false;

    string line;
    while (getline(in, line)) {
        auto pos = line.find_first_not_of(" \t\r\n");
        if (pos == string::npos) continue;
        if (line[0] == '#') continue;

        auto eq = line.find('=');
        if (eq == string::npos) continue;

        string key = line.substr(0, eq);
        string val = line.substr(eq + 1);

        auto trim = [](string& s) {
            size_t a = s.find_first_not_of(" \t\r\n");
            size_t b = s.find_last_not_of(" \t\r\n");
            if (a == string::npos) { s.clear(); return; }
            s = s.substr(a, b - a + 1);
            };

        trim(key);
        trim(val);

        if (key == "CACHE_SIZE") cfg.CACHE_SIZE = stoull(val);
        else if (key == "BLOCK_SIZE") cfg.BLOCK_SIZE = stoull(val);
        else if (key == "ASSOCIATIVITY") cfg.ASSOCIATIVITY = (uint32_t)stoul(val);
        else if (key == "REPLACEMENT_POLICY") cfg.REPLACEMENT_POLICY = val;
        else if (key == "WRITE_POLICY") cfg.WRITE_POLICY = val;
        else if (key == "WRITE_ALLOCATE") cfg.WRITE_ALLOCATE = stoi(val);
    }
    return true;
}

bool load_trace_file(const string& filename, vector<TraceEntry>& out) {
    ifstream in(filename);
    if (!in) return false;

    string type, addrstr;
    while (in >> type >> addrstr) {
        if (type.size() == 0) continue;
        char t = toupper(type[0]);
        uint32_t addr = 0;

        if (addrstr.size() > 2 && addrstr[0] == '0' && (addrstr[1] == 'x' || addrstr[1] == 'X')) {
            addr = (uint32_t)stoul(addrstr, nullptr, 16);
        }
        else {
            addr = (uint32_t)stoul(addrstr, nullptr, 10);
        }
        out.push_back({ t, addr });
    }
    return true;
}

int main(int argc, char** argv) {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    if (argc != 3) {
        cerr << "Usage: ./cache_sim <config_file> <trace_file>\n";
        return 1;
    }

    string config_file = argv[1];
    string trace_file = argv[2];

    Config cfg;
    if (!parse_config_file(config_file, cfg)) {
        cerr << "Could not open or parse config file: " << config_file << "\n";
        return 1;
    }

    if (cfg.CACHE_SIZE == 0 || cfg.BLOCK_SIZE == 0) {
        cerr << "CACHE_SIZE and BLOCK_SIZE must be > 0\n";
        return 1;
    }

    if (!is_power_of_two(cfg.BLOCK_SIZE)) {
        cerr << "BLOCK_SIZE must be a power of two\n";
        return 1;
    }

    vector<TraceEntry> trace;
    if (!load_trace_file(trace_file, trace)) {
        cerr << "Could not open trace file: " << trace_file << "\n";
        return 1;
    }

    CacheSim sim(cfg);
    for (auto& te : trace) {
        sim.access(te);
    }

    sim.print_stats();
    return 0;
}
