#pragma once

#include <spdlog/fmt/ostr.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <memory>
#include <string>

#include "util/Formatters.h"

class Logger {
   public:
    static Logger& instance() {
        static Logger instance;
        return instance;
    }

    // Delete copy constructor and assignment operator
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // Get loggers for different components
    static const std::shared_ptr<spdlog::logger> algo() { return instance().algoLogger; }

    // Initialize loggers with custom settings
    static void init(spdlog::level::level_enum level, std::filesystem::path out) {
        auto& logger = instance();
        if (logger.initialized) throw std::runtime_error("Logger is already initialized");
        logger.initialized = true;

        auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_st>();

        // Algorithm logger (console + file: out with `.log` extension)
        auto algoFile = out.parent_path() / (out.stem().string() + ".log");
        auto algoFileSink = std::make_shared<spdlog::sinks::basic_file_sink_st>(algoFile);
        logger.algoLogger = std::make_shared<spdlog::logger>("alg", spdlog::sinks_init_list{algoFileSink, consoleSink});

        // Set patterns
        const std::string pattern = "[%Y-%m-%d %H:%M:%S] [%^%l%$] %v";
        logger.algoLogger->set_pattern(pattern);
        consoleSink->set_pattern("[%^%l%$] %v");

        // Set log levels
        logger.algoLogger->set_level(level);

        // Register loggers
        spdlog::register_logger(logger.algoLogger);
    }

   private:
    Logger() {
        // empty logger, needs initialization to set up sinks
        algoLogger = std::make_shared<spdlog::logger>("alg", spdlog::sinks_init_list{});
        algoLogger->set_level(spdlog::level::off);
    };
    ~Logger() = default;

    bool initialized = false;

    std::shared_ptr<spdlog::logger> algoLogger;
};
