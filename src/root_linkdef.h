// The nested vector types written to the output tree, which ROOT needs
// dictionaries for. CMake generates these at build time.
//
// int64_t is "long" on Linux but "long long" on macOS, so both are listed.
#ifdef __CLING__
#pragma link C++ class std::vector<std::vector<float>> + ;
#pragma link C++ class std::vector<std::vector<int>> + ;
#pragma link C++ class std::vector<std::vector<long>> + ;
#pragma link C++ class std::vector<std::vector<long long>> + ;
#endif
