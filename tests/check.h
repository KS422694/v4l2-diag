#pragma once
#include <iostream>
#include <cstdlib>
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << __FILE__ << ":" << __LINE__ << " " #cond " failed\n";                     \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)
