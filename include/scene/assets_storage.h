#pragma once
#include "assimp_wrapper/model.h"
#include <unordered_map>

namespace scene
{

    class AssetsStorage final
    {
    public:
        using shared_model_ptr = std::shared_ptr<const assimp_wrapper::model_t>;

    private:
        std::unordered_map<std::string, shared_model_ptr> models_map_;

    public:
        // silently ignores push if contains model with the same model
        auto push_model(const std::string &model_file_path, assimp_wrapper::model_t &&model) -> shared_model_ptr;
        auto get_model(const std::string &model_file_path) const -> shared_model_ptr;
        void erase_model(const std::string &model_file_path);
    };

} // namespace scene