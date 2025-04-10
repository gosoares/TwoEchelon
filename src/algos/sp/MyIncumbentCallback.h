#pragma once

#include <ilcplex/ilocplex.h>

#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/sp/SpData.h"
#include "data/Solution.h"

struct MyIncumbentCallback : public IloCplex::IncumbentCallbackI {
    SpData& data;
    IteratedLocalSearchAlgo& ilsAlgo;

    MyIncumbentCallback(IloEnv env, SpData& data, IteratedLocalSearchAlgo& ilsAlgo)
        : IloCplex::IncumbentCallbackI(env)
        , data(data)
        , ilsAlgo(ilsAlgo) {}

    void main() {
        // ############ Recover Solution ##############
        for (int i = 0; i < data.data.nbSatellites + 1; ++i) {
            for (int j = 0; j < data.data.nbSatellites + 1; ++j) {
                getValues(data.xValues[i][j], data.x[i][j]);
            }
        }
        getValues(data.yValues, data.y);
        for (int i : data.data.satellites) {
            getValues(data.WValues[i], data.W[i]);
        }

        Solution modelSolution = *(data.recoverSolution(data.xValues, data.yValues, data.WValues));
        Solution solution = ilsAlgo.runIteration(data.data, modelSolution);

        if (solution.costViol < modelSolution.costViol) {
            SPDLOG_LOGGER_INFO(
                Logger::algo(), "SP: Found better solution: {} -> {}", modelSolution.costViol, solution.costViol
            );
        } else if (solution.costViol > modelSolution.costViol) {
            SPDLOG_LOGGER_INFO(
                Logger::algo(), "SP: Found worse solution: {} -> ", modelSolution.costViol, solution.costViol
            );
        }

        checkSolution(solution);
        checkSolution(modelSolution);
    }

    void checkSolution(const Solution& solution) {
        if (solution.costViol < data.bestSolution->costViol) {
            data.bestSolution = std::make_shared<Solution>(solution);
            SPDLOG_LOGGER_INFO(Logger::algo(), "SP: New incumbent: {}", data.bestSolution->costViol.cost);

            if (getBestObjValue() > solution.costViol.cost) {
                abort();
            }
        }
    }

    IloCplex::CallbackI* duplicateCallback() const {
        return new (getEnv()) MyIncumbentCallback(getEnv(), data, ilsAlgo);
    }
};
