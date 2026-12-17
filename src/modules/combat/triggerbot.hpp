#pragma once
#include "../module_support.hpp"
#include "trigger_config.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>

namespace modules
{
    class triggerbot : public module
    {
    public:
        triggerbot() : module("triggerbot", "Combat", "triggerbot") {}
        ~triggerbot() override { request_reset(); }
        void run(::cache&) override;
        void render_overlay() override;
        bool render_when_disabled() const override { return true; }
        void render_options() override;
        void cancel_on_client_thread();
        void on_render_shutdown() override { cancel_on_client_thread(); }
        void on_enable(::cache&) override;
        void on_disable(::cache&) override;
        float get_options_height() override { return 340.f; }
        void visit_config(config_visitor& visitor) override
        {
            if (trigger_engine::visit_config(visitor, settings)) {
                request_reset();
            }
        }
    private:
        // Only the settings/reset transport lives in C++; gameplay state is Java-owned.
        struct adapter_runtime {
            std::atomic<std::uint64_t> reset_generation{1};
            std::mutex submission_mutex;
        };
        void request_reset();
        trigger_engine::config settings{};
        adapter_runtime state{};
    };
}
