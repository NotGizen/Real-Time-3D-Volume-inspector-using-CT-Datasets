#pragma once

#define LOG(...) do { printf(__VA_ARGS__); Utility::Printf(__VA_ARGS__); } while (0)


class Dicom
{
public:
     void Init();
};



