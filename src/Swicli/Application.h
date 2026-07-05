#pragma once

#include <string>

namespace Swickle {
class Database;
}

namespace Swicli {

class Application {
public:
    int Run(int argc, char** argv);

private:
    // Execute one SQL statement and print its result (or an error).
    void RunSql(Swickle::Database& db, const std::string& sql);
};

} // namespace Swicli
