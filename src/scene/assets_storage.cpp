#include "scene/assets_storage.h"

using namespace assimp_wrapper;
using namespace scene;

auto AssetsStorage::push_model(const std::string &model_file_path, assimp_wrapper::model_t &&model)
    -> shared_model_ptr
{
    if (auto existing = get_model(model_file_path); existing != nullptr)
        return existing;

    auto [it, inserted] = models_map_.emplace(
        model_file_path, 
        std::make_shared<const model_t>(std::move(model))
    );
    return it->second;
}

auto AssetsStorage::get_model(const std::string &model_file_path) const
    -> shared_model_ptr
{
    if (auto it = models_map_.find(model_file_path); it != models_map_.end())
        return it->second;
    else
        return nullptr;
}

void AssetsStorage::erase_model(const std::string &model_file_path)
{
    models_map_.erase(model_file_path);
}
