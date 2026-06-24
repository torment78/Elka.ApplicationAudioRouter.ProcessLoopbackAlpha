#pragma once

#include <windows.h>

constexpr int ElkaPlDeviceIdChars = 512;
constexpr int ElkaPlMaxChannels = 512;

struct ElkaPlRouteSpec
{
    int Enabled;
    DWORD ProcessId;
    int ChannelStart;
    int ChannelCount;
    int OutputChannelCount;
    wchar_t DeviceId[ElkaPlDeviceIdChars];
};

extern "C"
{
    __declspec(dllexport) int __cdecl ElkaPl_ListProcesses(wchar_t* buffer, int bufferChars);
    __declspec(dllexport) int __cdecl ElkaPl_ListRenderDevices(wchar_t* buffer, int bufferChars);
    __declspec(dllexport) int __cdecl ElkaPl_Start(const ElkaPlRouteSpec* routes, int routeCount, wchar_t* message, int messageChars);
    __declspec(dllexport) void __cdecl ElkaPl_Stop();
    __declspec(dllexport) int __cdecl ElkaPl_GetMeters(float* meters, int meterCount);
    __declspec(dllexport) int __cdecl ElkaPl_GetStatus(wchar_t* buffer, int bufferChars);
}

