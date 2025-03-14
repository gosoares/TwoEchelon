#pragma once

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
    static const std::shared_ptr<spdlog::logger> solution() { return instance().solutionLogger; }
    static const std::shared_ptr<spdlog::logger> solEvolution() { return instance().solEvolutionLogger; }

    // Initialize loggers with custom settings
    static void init(spdlog::level::level_enum level, std::filesystem::path out) {
        auto& logger = instance();

        if (logger.initialized) throw std::runtime_error("Logger is already initialized");
        logger.initialized = true;

        auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_st>();

        // Algorithm logger (console + file: out with `_algo` suffix)
        auto algoFile = out.parent_path() / (out.stem().string() + "_algo" + out.extension().string());
        auto algoFileSink = std::make_shared<spdlog::sinks::basic_file_sink_st>(algoFile);
        logger.algoLogger = std::make_shared<spdlog::logger>("alg", spdlog::sinks_init_list{algoFileSink, consoleSink});

        // Solution logger (file + console)
        auto solutionFileSink = std::make_shared<spdlog::sinks::basic_file_sink_st>(out);
        logger.solutionLogger =
            std::make_shared<spdlog::logger>("sol", spdlog::sinks_init_list{solutionFileSink, consoleSink});

        // Solution evolution logger (console + file: out with `_evo` suffix)
        auto solEvoFile = out.parent_path() / (out.stem().string() + "_evo" + out.extension().string());
        auto solEvolutionFileSink = std::make_shared<spdlog::sinks::basic_file_sink_st>(solEvoFile, true);
        logger.solEvolutionLogger =
            std::make_shared<spdlog::logger>("evo", spdlog::sinks_init_list{solEvolutionFileSink, consoleSink});

        // Set patterns
        const std::string pattern = "[%Y-%m-%d %H:%M:%S] [%^%l%$] [%n] %v";
        logger.algoLogger->set_pattern(pattern);
        logger.solutionLogger->set_pattern(pattern);
        logger.solEvolutionLogger->set_pattern(pattern);
        consoleSink.get()->set_pattern("[%^%l%$] [%n] %v");

        // Set log levels
        logger.algoLogger->set_level(level);
        logger.solutionLogger->set_level(level);
        logger.solEvolutionLogger->set_level(level);

        // Register loggers
        spdlog::register_logger(logger.algoLogger);
        spdlog::register_logger(logger.solutionLogger);
        spdlog::register_logger(logger.solEvolutionLogger);
    }

   private:
    Logger() = default;
    ~Logger() = default;

    bool initialized = false;

    std::shared_ptr<spdlog::logger> appLogger;
    std::shared_ptr<spdlog::logger> algoLogger;
    std::shared_ptr<spdlog::logger> solutionLogger;
    std::shared_ptr<spdlog::logger> solEvolutionLogger;
};
