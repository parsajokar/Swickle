add_library(Swickle STATIC)

target_sources(
    Swickle
    PRIVATE

    ../../include/Swickle/Swickle.h
    ../../include/Swickle/Database.h
    ../../include/Swickle/Pager.h
    ../../include/Swickle/Node.h
    ../../include/Swickle/BTree.h
    ../../include/Swickle/Catalog.h
    ../../include/Swickle/Value.h
    ../../include/Swickle/Record.h
    ../../include/Swickle/SqlError.h
    ../../include/Swickle/Lexer.h
    ../../include/Swickle/Column.h
    ../../include/Swickle/Ast.h
    ../../include/Swickle/Parser.h
    ../../include/Swickle/Evaluator.h
    ../../include/Swickle/Executor.h

    Database.cpp
    Pager.cpp
    Node.cpp
    BTree.cpp
    Catalog.cpp
    Record.cpp
    Lexer.cpp
    Parser.cpp
    Evaluator.cpp
    Executor.cpp
)

target_include_directories(
    Swickle
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
