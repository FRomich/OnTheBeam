
#include "TensorRTModel.h"

#include "MessageLog.h"

#include <NvInfer.h>
#include <cuda_runtime_api.h>

#include <fstream>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <algorithm>

namespace
{
    class TensorRTLogger final : public nvinfer1::ILogger
    {
    public:
        void log(Severity severity, const char* message) noexcept override
        {
            int level = LOG_VERBOSE;
            if (severity == Severity::kINTERNAL_ERROR || severity == Severity::kERROR)
            {
                level = LOG_ERROR;
            }
            else if (severity == Severity::kWARNING)
            {
                level = LOG_WARNING;
            }
            else
            {
                return;
            }

            LOG_MESSAGE(QStringLiteral("[TensorRT] %1")
                .arg(QString::fromUtf8(message ? message : "")), level);
        }
    };

    TensorRTLogger g_logger;

    bool checkCuda(cudaError_t status, const char* operation)
    {
        if (status != cudaSuccess)
        {
            LOG_MESSAGE(QStringLiteral("[CUDA] %1: %2")
                .arg(QString::fromLatin1(operation),
                    QString::fromLatin1(cudaGetErrorString(status))),
                LOG_ERROR);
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
    int inputSize = 0;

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

    struct ExecutionSlot
    {
        std::unique_ptr<nvinfer1::IExecutionContext> context;
        cudaStream_t stream = nullptr;
        std::vector<TensorInfo> tensors;
        std::vector<std::vector<float>> hostOutputs;
        std::mutex mutex;

        ~ExecutionSlot()
        {
            destroy();
        }

        void destroy()
        {
            context.reset();
            tensors.clear();
            hostOutputs.clear();
            if (stream)
            {
                cudaStreamSynchronize(stream);
                cudaStreamDestroy(stream);
                stream = nullptr;
            }
        }
    };

    std::vector<std::unique_ptr<ExecutionSlot>> executionSlots;

    ~Impl()
    {
        reset();
    }

    void reset()
    {
        executionSlots.clear();
        engine.reset();
        runtime.reset();
        inputSize = 0;
    }

    bool createSlot()
    {
        auto slot = std::make_unique<ExecutionSlot>();
        if (!checkCuda(cudaStreamCreate(&slot->stream), "cudaStreamCreate"))
            return false;

        slot->context.reset(engine->createExecutionContext());
        if (!slot->context)
        {
            LOG_MESSAGE(QStringLiteral("Cannot create execution context"), LOG_ERROR);
            return false;
        }

        const int32_t tensorCount = engine->getNbIOTensors();
        for (int32_t i = 0; i < tensorCount; ++i)
        {
            const char* name = engine->getIOTensorName(i);
            TensorInfo info;
            info.name = name;
            info.mode = engine->getTensorIOMode(name);
            info.dataType = engine->getTensorDataType(name);
            info.dimensions = engine->getTensorShape(name);
            info.volume = tensorVolume(info.dimensions);
            info.bytes = info.volume * dataTypeSize(info.dataType);
            if (info.volume == 0 || info.bytes == 0)
            {
                LOG_MESSAGE(QStringLiteral("Invalid tensor size: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }

            void* ptr = nullptr;
            if (!checkCuda(cudaMalloc(&ptr, info.bytes), "cudaMalloc"))
                return false;
            info.device.reset(ptr);

            if (info.mode == nvinfer1::TensorIOMode::kINPUT &&
                !slot->context->setInputShape(info.name.c_str(), info.dimensions))
            {
                LOG_MESSAGE(QStringLiteral("Cannot set input shape: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }
            if (!slot->context->setTensorAddress(info.name.c_str(), info.device.get()))
            {
                LOG_MESSAGE(QStringLiteral("Cannot set tensor address: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }
            slot->tensors.push_back(std::move(info));
        }

        slot->hostOutputs.clear();
        executionSlots.push_back(std::move(slot));
        return true;
    }

    bool slotReady(size_t index) const
    {
        return index < executionSlots.size() &&
            executionSlots[index] &&
            executionSlots[index]->context &&
            executionSlots[index]->stream;
    }

    bool recreateSlot(size_t index)
    {
        if (index >= executionSlots.size())
            return false;

        executionSlots[index].reset();
        auto slot = std::make_unique<ExecutionSlot>();
        if (!checkCuda(cudaStreamCreate(&slot->stream), "cudaStreamCreate"))
            return false;

        slot->context.reset(engine->createExecutionContext());
        if (!slot->context)
        {
            LOG_MESSAGE(QStringLiteral("Cannot create execution context"), LOG_ERROR);
            return false;
        }

        const int32_t tensorCount = engine->getNbIOTensors();
        for (int32_t i = 0; i < tensorCount; ++i)
        {
            const char* name = engine->getIOTensorName(i);
            TensorInfo info;
            info.name = name;
            info.mode = engine->getTensorIOMode(name);
            info.dataType = engine->getTensorDataType(name);
            info.dimensions = engine->getTensorShape(name);
            info.volume = tensorVolume(info.dimensions);
            info.bytes = info.volume * dataTypeSize(info.dataType);
            if (info.volume == 0 || info.bytes == 0)
            {
                LOG_MESSAGE(QStringLiteral("Invalid tensor size: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }

            void* ptr = nullptr;
            if (!checkCuda(cudaMalloc(&ptr, info.bytes), "cudaMalloc"))
                return false;
            info.device.reset(ptr);

            if (info.mode == nvinfer1::TensorIOMode::kINPUT &&
                !slot->context->setInputShape(info.name.c_str(), info.dimensions))
            {
                LOG_MESSAGE(QStringLiteral("Cannot set input shape: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }
            if (!slot->context->setTensorAddress(info.name.c_str(), info.device.get()))
            {
                LOG_MESSAGE(QStringLiteral("Cannot set tensor address: %1")
                    .arg(QString::fromStdString(info.name)), LOG_ERROR);
                return false;
            }
            slot->tensors.push_back(std::move(info));
        }

        executionSlots[index] = std::move(slot);
        return true;
    }

    void destroySlot(size_t index)
    {
        if (index < executionSlots.size() && executionSlots[index])
            executionSlots[index]->destroy();
    }

    bool initialize(const std::string& enginePath)
    {
        reset();

        // Read serialized engine
        std::ifstream file(enginePath, std::ios::binary | std::ios::ate);

        if (!file)
        {
            LOG_MESSAGE(QStringLiteral("Cannot open engine: %1")
                .arg(QString::fromStdString(enginePath)), LOG_ERROR);
            return false;
        }

        const auto fileSize = file.tellg();

        if (fileSize <= 0)
        {
            LOG_MESSAGE(QStringLiteral("Engine file is empty"), LOG_ERROR);
            return false;
        }

        std::vector<char> engineData(
            static_cast<size_t>(fileSize)
        );

        file.seekg(0, std::ios::beg);

        if (!file.read(engineData.data(), fileSize))
        {
            LOG_MESSAGE(QStringLiteral("Cannot read engine file"), LOG_ERROR);
            return false;
        }

        // TensorRT runtime
        runtime.reset(
            nvinfer1::createInferRuntime(g_logger)
        );

        if (!runtime)
        {
            LOG_MESSAGE(QStringLiteral("Cannot create TensorRT runtime"), LOG_ERROR);
            reset();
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
            LOG_MESSAGE(QStringLiteral("Cannot deserialize TensorRT engine"), LOG_ERROR);
            reset();
            return false;
        }

        const int32_t tensorCount = engine->getNbIOTensors();

        for (int32_t i = 0; i < tensorCount; ++i)
        {
            const char* name = engine->getIOTensorName(i);
            const nvinfer1::Dims dimensions = engine->getTensorShape(name);

            if (engine->getTensorIOMode(name) == nvinfer1::TensorIOMode::kINPUT &&
                dimensions.nbDims >= 4 && dimensions.d[2] > 0)
            {
                inputSize = dimensions.d[2];
            }
        }

        if (!createSlot())
        {
            reset();
            return false;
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

int TensorRTModel::inputSize() const noexcept
{
    return m_impl ? m_impl->inputSize : 0;
}

bool TensorRTModel::prepareWorkers(int workerCount)
{
    if (!m_impl || !m_impl->engine || workerCount < 1)
        return false;

    while (static_cast<int>(m_impl->executionSlots.size()) < workerCount)
    {
        if (!m_impl->createSlot())
            return false;
    }

    for (int index = 0; index < workerCount; ++index)
    {
        if (!m_impl->slotReady(static_cast<size_t>(index)) &&
            !m_impl->recreateSlot(static_cast<size_t>(index)))
        {
            return false;
        }
    }
    return true;
}

bool TensorRTModel::infer(
    int workerIndex,
    const std::vector<std::vector<float>>& inputs,
    std::vector<std::vector<float>>& outputs)
{
    if (!m_impl || !m_impl->engine || workerIndex < 0 ||
        !m_impl->slotReady(static_cast<size_t>(workerIndex)))
    {
        LOG_MESSAGE(QStringLiteral("TensorRT model is not loaded"), LOG_ERROR);
        return false;
    }

    Impl::ExecutionSlot& slot = *m_impl->executionSlots[static_cast<size_t>(workerIndex)];
    std::lock_guard<std::mutex> lock(slot.mutex);

    auto fail = [this, workerIndex]()
    {
        m_impl->destroySlot(static_cast<size_t>(workerIndex));
        return false;
    };

    size_t inputIndex = 0;
    size_t outputCount = 0;

    for (const auto& tensor : slot.tensors)
    {
        if (tensor.mode == nvinfer1::TensorIOMode::kINPUT)
            ++inputIndex;
        else if (tensor.mode == nvinfer1::TensorIOMode::kOUTPUT)
            ++outputCount;
    }

    if (inputs.size() != inputIndex)
    {
        LOG_MESSAGE(QStringLiteral("Unexpected input count"), LOG_ERROR);
        return fail();
    }

    if (slot.hostOutputs.size() != outputCount)
        slot.hostOutputs.resize(outputCount);

    inputIndex = 0;
    size_t outputIndex = 0;

    for (auto& tensor : slot.tensors)
    {
        if (tensor.dataType != nvinfer1::DataType::kFLOAT)
        {
            LOG_MESSAGE(QStringLiteral("Unsupported tensor type: %1")
                .arg(QString::fromStdString(tensor.name)), LOG_ERROR);
            return fail();
        }

        if (tensor.mode == nvinfer1::TensorIOMode::kINPUT)
        {
            if (inputs[inputIndex].size() != tensor.volume)
            {
                LOG_MESSAGE(QStringLiteral("Invalid input size: %1")
                    .arg(QString::fromStdString(tensor.name)), LOG_ERROR);
                return fail();
            }

            if (!checkCuda(
                cudaMemcpyAsync(
                    tensor.device.get(),
                    inputs[inputIndex].data(),
                    tensor.bytes,
                    cudaMemcpyHostToDevice,
                    slot.stream),
                "cudaMemcpyAsync H2D"))
            {
                return fail();
            }

            ++inputIndex;
        }
        else if (tensor.mode == nvinfer1::TensorIOMode::kOUTPUT)
        {
            if (slot.hostOutputs[outputIndex].size() != tensor.volume)
                slot.hostOutputs[outputIndex].resize(tensor.volume);
            ++outputIndex;
        }
    }

    if (!slot.context->enqueueV3(slot.stream))
    {
        LOG_MESSAGE(QStringLiteral("TensorRT enqueueV3 failed"), LOG_ERROR);
        return fail();
    }

    outputIndex = 0;

    for (auto& tensor : slot.tensors)
    {
        if (tensor.mode != nvinfer1::TensorIOMode::kOUTPUT)
            continue;

        if (!checkCuda(
            cudaMemcpyAsync(
                slot.hostOutputs[outputIndex].data(),
                tensor.device.get(),
                tensor.bytes,
                cudaMemcpyDeviceToHost,
                slot.stream),
            "cudaMemcpyAsync D2H"))
        {
            return fail();
        }

        ++outputIndex;
    }

    if (!checkCuda(cudaStreamSynchronize(slot.stream), "cudaStreamSynchronize"))
        return fail();

    outputs = slot.hostOutputs;
    return true;
}

bool TensorRTModel::isLoaded() const noexcept
{
    return m_impl &&
        m_impl->engine &&
        !m_impl->executionSlots.empty() &&
        m_impl->executionSlots.front() &&
        m_impl->executionSlots.front()->context;
}
