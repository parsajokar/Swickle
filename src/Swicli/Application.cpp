#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "Swickle/Database.h"
#include "Swickle/Executor.h"
#include "Swickle/SqlError.h"

#include "Application.h"

namespace Swicli {

namespace {

void PrintHelp()
{
    std::cout << "Type SQL statements ending with ';'. Supported:\n"
                 "  CREATE TABLE t (col INTEGER|TEXT [PRIMARY KEY], ...);\n"
                 "  INSERT INTO t [(cols)] VALUES (...);\n"
                 "  SELECT cols|* FROM t [WHERE expr];\n"
                 "  UPDATE t SET col = expr [WHERE expr];\n"
                 "  DELETE FROM t [WHERE expr];\n"
                 "  DROP TABLE t;\n"
                 "REPL commands:\n"
                 "  /tables   list tables\n"
                 "  /help     show this help\n"
                 "  /exit     quit\n";
}

// Print a SELECT result as an aligned text table.
void PrintResultSet(const Swickle::ResultSet& rs)
{
    const std::size_t ncols = rs.columns.size();
    std::vector<std::size_t> width(ncols);
    for (std::size_t c = 0; c < ncols; ++c) {
        width[c] = rs.columns[c].size();
    }
    std::vector<std::vector<std::string>> cells;
    cells.reserve(rs.rows.size());
    for (const auto& row : rs.rows) {
        std::vector<std::string> line;
        line.reserve(ncols);
        for (std::size_t c = 0; c < ncols; ++c) {
            std::string text = row[c].ToString();
            width[c] = std::max(width[c], text.size());
            line.push_back(std::move(text));
        }
        cells.push_back(std::move(line));
    }

    auto printRow = [&](const std::vector<std::string>& row) {
        for (std::size_t c = 0; c < ncols; ++c) {
            if (c) {
                std::cout << " | ";
            }
            std::cout << row[c];
            std::cout << std::string(width[c] - row[c].size(), ' ');
        }
        std::cout << "\n";
    };

    printRow(rs.columns);
    for (std::size_t c = 0; c < ncols; ++c) {
        if (c) {
            std::cout << "-+-";
        }
        std::cout << std::string(width[c], '-');
    }
    std::cout << "\n";
    for (const auto& line : cells) {
        printRow(line);
    }
    std::cout << "(" << rs.rows.size() << " row" << (rs.rows.size() == 1 ? "" : "s")
              << ")\n";
}

// Trim leading/trailing whitespace.
std::string Trim(const std::string& s)
{
    std::size_t begin = s.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return "";
    }
    std::size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(begin, end - begin + 1);
}

} // namespace

void Application::RunSql(Swickle::Database& db, const std::string& sql)
{
    try {
        Swickle::ExecResult result = db.ExecuteSql(sql);
        if (result.isQuery) {
            PrintResultSet(result.result);
        } else {
            std::cout << result.message << "\n";
        }
    } catch (const Swickle::SqlError& e) {
        std::cout << "Error: " << e.what() << "\n";
    }
}

int Application::Run(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: Swicli <database-file>" << std::endl;
        return 1;
    }

    Swickle::Database database(argv[1]);
    if (!database.IsOpen()) {
        std::cerr << "error: could not open database '" << argv[1] << "'" << std::endl;
        return 1;
    }

    std::cout << "Swickle - SQL over a single file. /help for help, /exit to quit."
              << std::endl;

    const std::string prompt = std::filesystem::path(argv[1]).stem().string();

    std::string buffer;
    std::string line;
    while (true) {
        std::cout << (buffer.empty() ? prompt + "> " : std::string("   ...> "));
        if (!std::getline(std::cin, line)) {
            std::cout << std::endl;
            break; // EOF.
        }

        // REPL meta-commands are only recognised at the start of a statement.
        if (buffer.empty()) {
            std::string cmd = Trim(line);
            if (cmd == "/exit") {
                break;
            }
            if (cmd == "/help") {
                PrintHelp();
                continue;
            }
            if (cmd == "/tables") {
                for (const std::string& name : database.TableNames()) {
                    std::cout << name << "\n";
                }
                continue;
            }
            if (cmd.empty()) {
                continue;
            }
        }

        // Accumulate SQL until a ';' terminates the statement.
        if (!buffer.empty()) {
            buffer += ' ';
        }
        buffer += line;

        std::size_t semi;
        while ((semi = buffer.find(';')) != std::string::npos) {
            std::string statement = Trim(buffer.substr(0, semi));
            buffer.erase(0, semi + 1);
            if (!statement.empty()) {
                RunSql(database, statement);
            }
        }
    }

    database.Flush();
    return 0;
}

} // namespace Swicli
