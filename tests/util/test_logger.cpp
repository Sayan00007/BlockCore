#include <gtest/gtest.h>
#include "blockcore/util/Logger.hpp"

using namespace blockchain::util;

TEST(LoggerTest, SingletonIdentity) {
    auto& a = Logger::instance();
    auto& b = Logger::instance();
    EXPECT_EQ(&a, &b);
}

TEST(LoggerTest, InitializeAndLog) {
    auto& logger = Logger::instance();
    // Initialize with console only (no log dir), debug level
    logger.initialize("", true, LogLevel::kDebug);

    // These should not crash
    logger.debug("Debug message from test");
    logger.info("Info message from test");
    logger.warn("Warn message from test");
    logger.error("Error message from test");
    logger.flush();

    logger.shutdown();
}

TEST(LoggerTest, SetLevel) {
    auto& logger = Logger::instance();
    logger.initialize("", true, LogLevel::kInfo);

    EXPECT_EQ(logger.level(), LogLevel::kInfo);

    logger.setLevel(LogLevel::kDebug);
    EXPECT_EQ(logger.level(), LogLevel::kDebug);

    logger.setLevel(LogLevel::kError);
    EXPECT_EQ(logger.level(), LogLevel::kError);

    logger.shutdown();
}

TEST(LoggerTest, MacrosDoNotCrash) {
    auto& logger = Logger::instance();
    logger.initialize("", true, LogLevel::kTrace);

    // Macros should expand and call safely
    LOG_TRACE("trace via macro");
    LOG_DEBUG("debug via macro");
    LOG_INFO("info via macro");
    LOG_WARN("warn via macro");
    LOG_ERROR("error via macro");
    LOG_FATAL("fatal via macro");

    logger.flush();
    logger.shutdown();
}
