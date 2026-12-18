#include "cudacrash.h"

#include <cuda_runtime.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace CudaCrash {

namespace {

__global__ void illegalMemoryAccessKernel(int* ptr)
{
    *ptr = 42;
}

__global__ void deviceTrapKernel()
{
    __trap();
}

FaultResult makeFaultResult(const char* operation, cudaError_t err)
{
    FaultResult result;
    result.operation = operation;
    result.errorCode = static_cast<int>(err);
    const char* name = cudaGetErrorName(err);
    const char* desc = cudaGetErrorString(err);
    result.errorName = name ? name : "unknown";
    result.errorString = desc ? desc : "unknown error";
    return result;
}

} // namespace

DeviceInfo queryDeviceInfo()
{
    DeviceInfo info;
    int count = 0;
    cudaError_t err = cudaGetDeviceCount(&count);
    if (err != cudaSuccess || count <= 0) {
        const char* desc = cudaGetErrorString(err);
        info.error = (err != cudaSuccess && desc) ? desc : "no CUDA-capable device detected";
        return info;
    }

    int deviceId = 0;
    cudaGetDevice(&deviceId);

    cudaDeviceProp props{};
    err = cudaGetDeviceProperties(&props, deviceId);
    if (err != cudaSuccess) {
        const char* desc = cudaGetErrorString(err);
        info.error = desc ? desc : "failed to query CUDA device properties";
        return info;
    }

    int driverVersion = 0;
    int runtimeVersion = 0;
    cudaDriverGetVersion(&driverVersion);
    cudaRuntimeGetVersion(&runtimeVersion);

    info.available = true;
    info.deviceCount = count;
    info.deviceId = deviceId;
    std::strncpy(info.name, props.name, sizeof(info.name) - 1);
    info.name[sizeof(info.name) - 1] = '\0';
    info.major = props.major;
    info.minor = props.minor;
    info.multiProcessorCount = props.multiProcessorCount;
    info.totalMemoryMiB = static_cast<std::uint64_t>(props.totalGlobalMem) / (1024ULL * 1024ULL);
    info.driverVersion = driverVersion;
    info.runtimeVersion = runtimeVersion;
    return info;
}

FaultResult triggerIllegalMemoryAccess()
{
    int* invalidDevicePtr = reinterpret_cast<int*>(static_cast<std::uintptr_t>(0xdeadbeef0000ULL));
    illegalMemoryAccessKernel<<<1, 1>>>(invalidDevicePtr);
    cudaError_t err = cudaGetLastError();
    if (err == cudaSuccess)
        err = cudaDeviceSynchronize();
    return makeFaultResult("illegalMemoryAccessKernel", err);
}

FaultResult triggerDeviceTrap()
{
    deviceTrapKernel<<<1, 1>>>();
    cudaError_t err = cudaGetLastError();
    if (err == cudaSuccess)
        err = cudaDeviceSynchronize();
    return makeFaultResult("deviceTrapKernel", err);
}

FaultResult triggerHostMemcpyFault()
{
    void* deviceBuffer = nullptr;
    cudaError_t err = cudaMalloc(&deviceBuffer, 4096);
    if (err != cudaSuccess)
        return makeFaultResult("cudaMalloc", err);

    // Dereferenced on the host inside the CUDA runtime/driver to trigger a native crash.
    const void* invalidHostPtr = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x10));
    err = cudaMemcpy(deviceBuffer, invalidHostPtr, 4096, cudaMemcpyHostToDevice);
    cudaFree(deviceBuffer);
    return makeFaultResult("cudaMemcpy(HostToDevice)", err);
}

FaultResult triggerOutOfMemory()
{
    void* deviceBuffer = nullptr;
    const std::size_t impossibleSize = static_cast<std::size_t>(1) << 50;
    cudaError_t err = cudaMalloc(&deviceBuffer, impossibleSize);
    if (err == cudaSuccess && deviceBuffer)
        cudaFree(deviceBuffer);
    return makeFaultResult("cudaMalloc", err);
}

} // namespace CudaCrash
