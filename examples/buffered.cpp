#include "pgm/pgm_index_buffered.hpp"
#include <iostream>

int main() {
    pgm::BufferedPGMIndex<int, 64, 8> bindex; // ¦Å=64, buffer=8

    for (int i = 0; i < 50; i++) {
        bindex.insert(i * 2);
    }
    bindex.flush(); // ÊÖ¶¯ flush

    std::cout << "contains(10): " << bindex.contains(10) << std::endl;
    std::cout << "contains(11): " << bindex.contains(11) << std::endl;

    return 0;
}
