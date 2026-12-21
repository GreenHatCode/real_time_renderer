#pragma once
#include "assimp_wrapper/model.h"
#include <unordered_map>
#include "assimp_wrapper/model_loader.h"
#include <queue>
#include <mutex>
#include <thread>
#include "spdlog/spdlog.h"

namespace scene
{
    class AssetsStorage final
    {
    public:
        using shared_asset_ptr = std::shared_ptr<const assimp_wrapper::model_t>;
        using weak_asset_ptr = std::weak_ptr<const assimp_wrapper::model_t>;
        using load_callback = std::function<void(shared_asset_ptr)>;

        static std::size_t make_hash(const std::filesystem::path& path) {
            std::error_code ec;
            auto canonical = std::filesystem::weakly_canonical(path, ec);
            const auto& target = ec ? path : canonical;
            return std::filesystem::hash_value(target);
        }

    private:
        struct pending_upload_t {
            assimp_wrapper::loaded_scene_t loaded_scene;;
            load_callback callback;
        };

        std::mutex queue_mutex_;
        std::queue<pending_upload_t> pending_queue_;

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

        void get_or_load_async(const std::filesystem::path& path, uint32_t postprocess_flags, load_callback on_ready = {}) {
            size_t path_hash = make_hash(path);
            if (auto existing = get_asset(path_hash); existing != nullptr) {
                if (on_ready) on_ready(existing);
                return;
            }

            std::thread([this, path, postprocess_flags, path_hash, on_ready = std::move(on_ready)]() mutable {
                try {
                    auto loaded = assimp_wrapper::ModelLoader::read_scene(path, postprocess_flags, path_hash);

                    std::lock_guard<std::mutex> lock(queue_mutex_);
                    pending_queue_.push(pending_upload_t{.loaded_scene = std::move(loaded), .callback = std::move(on_ready)});
                } catch (const std::exception& e) {
                    spdlog::error("Async model load failed for {}: {}", path.string(), e.what());
                }
            }).detach();
        }

        // runs on thread with OpenGL context and processes loaded Assimp scene
        void process_pending_uploads() {
            std::queue<pending_upload_t> local_queue;
            {
                std::lock_guard<std::mutex> lock(queue_mutex_);
                std::swap(local_queue, pending_queue_);
            }

            while (!local_queue.empty()) {
                auto item = std::move(local_queue.front());
                local_queue.pop();

                auto ptr = std::make_shared<const assimp_wrapper::model_t>(
                    model_loader_.build_model(item.loaded_scene)
                );
                models_map_[item.loaded_scene.path_hash] = ptr;

                if (item.callback) item.callback(ptr);
            }
        }

    };

} // namespace scene