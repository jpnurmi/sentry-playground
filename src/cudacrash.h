#ifndef CUDACRASH_H
#define CUDACRASH_H

#include <cstdint>

namespace CudaCrash {

struct DeviceInfo
{
    bool available = false;
    const char* error = "";
    int deviceCount = 0;
    int deviceId = 0;
    char name[256] = {};
    int major = 0;
    int minor = 0;
    int multiProcessorCount = 0;
    std::uint64_t totalMemoryMiB = 0;
    int driverVersion = 0;
    int runtimeVersion = 0;
};

struct FaultResult
{
    int errorCode = 0;
    const char* errorName = "";
    const char* errorString = "";
    const char* operation = "";
};

DeviceInfo queryDeviceInfo();

FaultResult triggerIllegalMemoryAccess();
FaultResult triggerDeviceTrap();
FaultResult triggerHostMemcpyFault();
FaultResult triggerOutOfMemory();

} // namespace CudaCrash

#endif // CUDACRASH_H
