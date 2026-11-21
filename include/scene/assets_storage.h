#pragma once
#include "assimp_wrapper/model.h"
#include <unordered_map>
#include "assimp_wrapper/model_loader.h"

namespace scene
{
    class AssetsStorage final
    {
    public:
        using shared_asset_ptr = std::shared_ptr<const assimp_wrapper::model_t>;
        using weak_asset_ptr = std::weak_ptr<const assimp_wrapper::model_t>;

        static std::size_t make_hash(const std::filesystem::path& path) {
            std::error_code ec;
            auto canonical = std::filesystem::weakly_canonical(path, ec);
            const auto& target = ec ? path : canonical;
            return std::filesystem::hash_value(target);
        }

    private:
        std::unordered_map<std::size_t, weak_asset_ptr> models_map_;
        assimp_wrapper::ModelLoader model_loader_;

    public:
        shared_asset_ptr get_asset(std::size_t path_hash) const {
            if (auto it = models_map_.find(path_hash); it != models_map_.end()) {
                return it->second.lock(); 
            }
            return nullptr;
        }

        shared_asset_ptr get_asset(const std::filesystem::path& path) const {
            return get_asset(make_hash(path));
        }

        // silently ignores push if contains model with the same model
        shared_asset_ptr push_asset(const std::filesystem::path& path, assimp_wrapper::model_t&& model) {
            size_t path_hash = make_hash(path);
            if (auto existing = get_asset(path_hash); existing != nullptr) {
                return existing;
            }
            auto ptr = std::make_shared<const assimp_wrapper::model_t>(std::move(model));
            models_map_[path_hash] = ptr;
            return ptr;
        }

        shared_asset_ptr get_or_load(const std::filesystem::path &path, uint32_t postprocess_flags) {
            size_t path_hash = make_hash(path);
            if (auto existing = get_asset(path_hash); existing != nullptr) {
                return existing;
            }

            auto ptr = std::make_shared<const assimp_wrapper::model_t>(model_loader_.load_model(path, postprocess_flags));
            models_map_[path_hash] = ptr;
            return ptr;
        }

    };

} // namespace scene