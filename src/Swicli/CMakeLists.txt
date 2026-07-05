add_executable(Swicli)

target_sources(
    Swicli
    PRIVATE

    Application.h

    Main.cpp
    Application.cpp
)

target_link_libraries(Swicli PRIVATE Swickle)
