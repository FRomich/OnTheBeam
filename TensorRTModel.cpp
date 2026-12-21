
#include "TensorRTModel.h"

#include <NvInfer.h>
#include <cuda_runtime_api.h>

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <algorithm>

#include <QDebug>

namespace
{
    class TensorRTLogger final : public nvinfer1::ILogger
    {
    public:
        void log(Severity severity, const char* message) noexcept override
        {
            if (severity <= Severity::kWARNING)
                qDebug() << "[TensorRT] " << message << '\n';
        }
    };

    TensorRTLogger g_logger;

    bool checkCuda(cudaError_t status, const char* operation)
    {
        if (status != cudaSuccess)
        {
            qDebug() << "[CUDA] " << operation << ": "
                << cudaGetErrorString(status) << '\n';
            return false;
        }

        return true;
    }

    struct CudaDeleter
    {
        void operator()(void* ptr) const noexcept
        {
            if (ptr)
                cudaFree(ptr);
        }
    };

    using CudaBuffer = std::unique_ptr<void, CudaDeleter>;
}

class TensorRTModel::Impl
{
public:
    std::unique_ptr<nvinfer1::IRuntime> runtime;
    std::unique_ptr<nvinfer1::ICudaEngine> engine;
    std::unique_ptr<nvinfer1::IExecutionContext> context;

    cudaStream_t stream = nullptr;
    std::mutex inferMutex;

    struct TensorInfo
    {
        std::string name;
        nvinfer1::TensorIOMode mode;
        nvinfer1::DataType dataType;
        nvinfer1::Dims dimensions;
        size_t volume = 0;
        size_t bytes = 0;
        CudaBuffer device;
    };

    std::vector<TensorInfo> tensors;

    ~Impl()
    {
        context.reset();
        engine.reset();
        runtime.reset();

        if (stream)
            cudaStreamDestroy(stream);
    }

    bool initialize(const std::string& enginePath)
    {
        // Read serialized engine
        std::ifstream file(enginePath, std::ios::binary | std::ios::ate);

        if (!file)
        {
            qDebug() << "Cannot open engine: " << enginePath << '\n';
            return false;
        }

        const auto fileSize = file.tellg();

        if (fileSize <= 0)
        {
            qDebug() << "Engine file is empty\n";
            return false;
        }

        std::vector<char> engineData(
            static_cast<size_t>(fileSize)
        );

        file.seekg(0, std::ios::beg);

        if (!file.read(engineData.data(), fileSize))
        {
            qDebug() << "Cannot read engine file\n";
            return false;
        }

        // CUDA stream
        if (!checkCuda(
            cudaStreamCreate(&stream),
            "cudaStreamCreate"))
        {
            return false;
        }

        // TensorRT runtime
        runtime.reset(
            nvinfer1::createInferRuntime(g_logger)
        );

        if (!runtime)
        {
            qDebug() << "Cannot create TensorRT runtime\n";
            return false;
        }

        // Deserialize engine
        engine.reset(
            runtime->deserializeCudaEngine(
                engineData.data(),
                engineData.size()
            )
        );

        if (!engine)
        {
            qDebug() << "Cannot deserialize TensorRT engine\n";
            return false;
        }

        // Execution context
        context.reset(engine->createExecutionContext());

        if (!context)
        {
            qDebug() << "Cannot create execution context\n";
            return false;
        }

        // Read tensor information
        const int32_t tensorCount = engine->getNbIOTensors();

        qDebug() << "\nTensorRT engine loaded successfully\n";
        qDebug() << "I/O tensors: " << tensorCount << "\n\n";

        for (int32_t i = 0; i < tensorCount; ++i)
        {
            const char* name = engine->getIOTensorName(i);

            TensorInfo info;
            info.name = name;
            info.mode = engine->getTensorIOMode(name);
            info.dataType = engine->getTensorDataType(name);
            info.dimensions = engine->getTensorShape(name);

            qDebug()
                << (info.mode == nvinfer1::TensorIOMode::kINPUT
                    ? "[INPUT]  "
                    : "[OUTPUT] ")
                << info.name
                << " | Type: " << dataTypeName(info.dataType)
                << " | Shape: " << dimensionsToString(info.dimensions)
                << '\n';

            tensors.push_back(std::move(info));
        }

        for (auto& info : tensors)
        {
            info.volume = tensorVolume(info.dimensions);
            info.bytes = info.volume * dataTypeSize(info.dataType);

            if (info.volume == 0 || info.bytes == 0)
            {
                qDebug() << "Invalid tensor size: " << info.name << '\n';
                return false;
            }

            void* ptr = nullptr;

            if (!checkCuda(cudaMalloc(&ptr, info.bytes), "cudaMalloc"))
                return false;

            info.device.reset(ptr);

            if (info.mode == nvinfer1::TensorIOMode::kINPUT &&
                !context->setInputShape(info.name.c_str(), info.dimensions))
            {
                qDebug() << "Cannot set input shape: " << info.name << '\n';
                return false;
            }

            if (!context->setTensorAddress(info.name.c_str(), info.device.get()))
            {
                qDebug() << "Cannot set tensor address: " << info.name << '\n';
                return false;
            }
        }

        return true;
    }

    static size_t tensorVolume(const nvinfer1::Dims& dims)
    {
        if (dims.nbDims <= 0)
            return 0;

        size_t volume = 1;

        for (int i = 0; i < dims.nbDims; ++i)
        {
            if (dims.d[i] < 0)
                return 0;

            volume *= static_cast<size_t>(dims.d[i]);
        }

        return volume;
    }

    static size_t dataTypeSize(nvinfer1::DataType type)
    {
        switch (type)
        {
        case nvinfer1::DataType::kFLOAT: return 4;
        case nvinfer1::DataType::kHALF:  return 2;
        case nvinfer1::DataType::kINT8:  return 1;
        case nvinfer1::DataType::kINT32: return 4;
        case nvinfer1::DataType::kBOOL:  return 1;
        case nvinfer1::DataType::kUINT8: return 1;
        default: return 0;
        }
    }

    static std::string dataTypeName(nvinfer1::DataType type)
    {
        switch (type)
        {
        case nvinfer1::DataType::kFLOAT: return "FP32";
        case nvinfer1::DataType::kHALF:  return "FP16";
        case nvinfer1::DataType::kINT8:  return "INT8";
        case nvinfer1::DataType::kINT32: return "INT32";
        case nvinfer1::DataType::kBOOL:  return "BOOL";
        case nvinfer1::DataType::kUINT8: return "UINT8";
        default: return "UNKNOWN";
        }
    }

    static std::string dimensionsToString(const nvinfer1::Dims& dims)
    {
        std::string result = "[";

        for (int i = 0; i < dims.nbDims; ++i)
        {
            if (i > 0)
                result += ", ";

            result += std::to_string(dims.d[i]);
        }

        result += "]";
        return result;
    }
};

TensorRTModel::TensorRTModel()
    : m_impl(std::make_unique<Impl>())
{
}

TensorRTModel::~TensorRTModel() = default;

bool TensorRTModel::load(const std::string& enginePath)
{
    return m_impl->initialize(enginePath);
}

bool TensorRTModel::infer(
    const std::vector<std::vector<float>>& inputs,
    std::vector<std::vector<float>>& outputs)
{
    if (!isLoaded())
    {
        qDebug() << "TensorRT model is not loaded\n";
        return false;
    }

    std::lock_guard<std::mutex> lock(m_impl->inferMutex);

    size_t inputIndex = 0;
    size_t outputCount = 0;

    for (const auto& tensor : m_impl->tensors)
    {
        if (tensor.mode == nvinfer1::TensorIOMode::kINPUT)
            ++inputIndex;
        else if (tensor.mode == nvinfer1::TensorIOMode::kOUTPUT)
            ++outputCount;
    }

    if (inputs.size() != inputIndex)
    {
        qDebug() << "Unexpected input count\n";
        return false;
    }

    outputs.resize(outputCount);

    inputIndex = 0;
    size_t outputIndex = 0;

    for (auto& tensor : m_impl->tensors)
    {
        if (tensor.dataType != nvinfer1::DataType::kFLOAT)
        {
            qDebug() << "Unsupported tensor type: " << tensor.name << '\n';
            return false;
        }

        if (tensor.mode == nvinfer1::TensorIOMode::kINPUT)
        {
            if (inputs[inputIndex].size() != tensor.volume)
            {
                qDebug() << "Invalid input size: " << tensor.name << '\n';
                return false;
            }

            if (!checkCuda(
                cudaMemcpyAsync(
                    tensor.device.get(),
                    inputs[inputIndex].data(),
                    tensor.bytes,
                    cudaMemcpyHostToDevice,
                    m_impl->stream),
                "cudaMemcpyAsync H2D"))
            {
                return false;
            }

            ++inputIndex;
        }
        else if (tensor.mode == nvinfer1::TensorIOMode::kOUTPUT)
        {
            outputs[outputIndex].resize(tensor.volume);
            ++outputIndex;
        }
    }

    if (!m_impl->context->enqueueV3(m_impl->stream))
    {
        qDebug() << "TensorRT enqueueV3 failed\n";
        return false;
    }

    outputIndex = 0;

    for (auto& tensor : m_impl->tensors)
    {
        if (tensor.mode != nvinfer1::TensorIOMode::kOUTPUT)
            continue;

        if (!checkCuda(
            cudaMemcpyAsync(
                outputs[outputIndex].data(),
                tensor.device.get(),
                tensor.bytes,
                cudaMemcpyDeviceToHost,
                m_impl->stream),
            "cudaMemcpyAsync D2H"))
        {
            return false;
        }

        ++outputIndex;
    }

    return checkCuda(
        cudaStreamSynchronize(m_impl->stream),
        "cudaStreamSynchronize");
}

bool TensorRTModel::isLoaded() const noexcept
{
    return m_impl &&
        m_impl->engine &&
        m_impl->context;
}
