#pragma once

#include <string>
#include <vector>
#include <memory>

class TensorRTModel
{
public:
    TensorRTModel();
    ~TensorRTModel();

    TensorRTModel(const TensorRTModel&) = delete;
    TensorRTModel& operator=(const TensorRTModel&) = delete;

    bool load(const std::string& enginePath);
    int inputSize() const noexcept;

    bool infer(
        const std::vector<std::vector<float>>& inputs,
        std::vector<std::vector<float>>& outputs
    );
    bool prepareWorkers(int workerCount);
    bool infer(
        int workerIndex,
        const std::vector<std::vector<float>>& inputs,
        std::vector<std::vector<float>>& outputs
    );

    bool isLoaded() const noexcept;

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};