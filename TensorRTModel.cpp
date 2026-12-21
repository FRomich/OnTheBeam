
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

    struct TensorInfo
    {
        std::string name;
        nvinfer1::TensorIOMode mode;
        nvinfer1::DataType dataType;
        nvinfer1::Dims dimensions;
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

            tensors.push_back(info);

            qDebug()
                << (info.mode == nvinfer1::TensorIOMode::kINPUT
                    ? "[INPUT]  "
                    : "[OUTPUT] ")
                << info.name
                << " | Type: " << dataTypeName(info.dataType)
                << " | Shape: " << dimensionsToString(info.dimensions)
                << '\n';
        }

        return true;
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
    const std::vector<float>& input,
    std::vector<float>& output)
{
    // To be implemented after inspecting RoMa engine I/O.
    (void)input;
    (void)output;

    qDebug()
        << "Inference is not implemented yet. "
        << "Inspect engine input/output tensors first.\n";

    return false;
}

bool TensorRTModel::isLoaded() const noexcept
{
    return m_impl &&
        m_impl->engine &&
        m_impl->context;
}
