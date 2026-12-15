#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2) return 2;
    const std::wstring mode = argv[1];
    if (mode == L"hang") {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        return 0;
    }
    if (mode == L"flood") {
        for (int i = 0; i < 20000; ++i)
            std::fputs("0123456789abcdef\n", stdout);
        return 0;
    }
    if (mode == L"recover") {
        if (argc < 3) return 2;
        const std::filesystem::path state(argv[2]);
        int count = 0;
        {
            std::ifstream in(state);
            if (in) in >> count;
        }
        ++count;
        {
            std::ofstream out(state, std::ios::trunc);
            if (!out) return 4;
            out << count;
        }
        if (count <= 3) return 5;
        std::puts("NVIDIA TEST GPU, 42, 2048, 16384, 61");
        return 0;
    }
    if (mode == L"valid") {
        std::puts("NVIDIA TEST GPU, 42, 2048, 16384, 61");
        return 0;
    }
    return 3;
}
