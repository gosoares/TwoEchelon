#pragma once

#include <ilcplex/ilocplex.h>

#include "algos/sp/SpData.h"

struct MyBranchCallback : public IloCplex::BranchCallbackI {
    const SpData& spData;

    MyBranchCallback(IloEnv env, const SpData& spData)
        : IloCplex::BranchCallbackI(env)
        , spData(spData) {}

    void main() {
        if (getBestObjValue() >= spData.bestSolution->costViol.cost) {
            SPDLOG_LOGGER_INFO(Logger::algo(), "Aborting Sp, BestObjValue: {}", getBestObjValue());
            abort();
        }

        if (getObjValue() >= spData.bestSolution->costViol.cost) {
            SPDLOG_LOGGER_DEBUG(Logger::algo(), "Prunning branch with solution with cost: {}", getObjValue());
            prune();
        }
    }

    IloCplex::CallbackI* duplicateCallback() const { return new (getEnv()) MyBranchCallback(getEnv(), spData); };
};
