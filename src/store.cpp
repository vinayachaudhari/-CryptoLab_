#include "store.h"

#include <fstream>

Store::Store(const std::string& path) : path_(path) {
    std::ifstream in(path_);
    std::string line;
    while (std::getline(in, line)) {
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        rows_[line.substr(0, tab)].push_back(line.substr(tab + 1));
    }
}

long Store::next_id(const std::string& table) const {
    auto it = rows_.find(table);
    return it == rows_.end() ? 1 : (long)it->second.size() + 1;
}

void Store::insert(const std::string& table, const std::string& row_json) {
    rows_[table].push_back(row_json);
    std::ofstream out(path_, std::ios::app);
    out << table << '\t' << row_json << '\n';
}

std::string Store::dump_json() const {
    std::string o = "{";
    bool first_t = true;
    for (const char* t : {"users", "sessions", "messages"}) {
        if (!first_t) o += ',';
        first_t = false;
        o += std::string("\"") + t + "\":[";
        auto it = rows_.find(t);
        if (it != rows_.end())
            for (size_t i = 0; i < it->second.size(); i++) {
                if (i) o += ',';
                o += it->second[i];
            }
        o += "]";
    }
    return o + "}";
}

void Store::clear() {
    rows_.clear();
    std::ofstream out(path_, std::ios::trunc);
}
