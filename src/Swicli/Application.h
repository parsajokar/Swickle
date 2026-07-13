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
    void RunSql(Swickle::Database& db, const std::string& sql);
};

} // namespace Swicli
