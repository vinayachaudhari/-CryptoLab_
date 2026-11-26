// Tiny persistent "database": append-only text file, one row per line as
//   <table>\t<row json>
// Used to show that only public values and ciphertext are ever stored.
#pragma once
#include <map>
#include <string>
#include <vector>

class Store {
public:
    explicit Store(const std::string& path);
    long next_id(const std::string& table) const;
    void insert(const std::string& table, const std::string& row_json);
    std::string dump_json() const;      // {"users":[...],"sessions":[...],"messages":[...]}
    void clear();
private:
    std::string path_;
    std::map<std::string, std::vector<std::string>> rows_;
};
