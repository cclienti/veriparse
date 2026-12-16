// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2013-2026 Christophe Clienti
#include <veriparse/passes/transformations/fsm_transform.hpp>
#include <veriparse/logger/logger.hpp>
#include <cstddef>

namespace Veriparse
{
namespace Passes
{
namespace Transformations
{

void FsmUnreachable::run(FsmMachine &machine) const
{
    const std::vector<bool> reached = machine.reachable();
    // From the last: removing a state renumbers the ones after it.
    for(std::size_t i = machine.states.size(); i-- > 0;) {
        if(!reached[i]) {
            machine.remove(i);
        }
    }
}

FsmPipeline make_fsm_pipeline(const FsmOptions &)
{
    FsmPipeline pipeline;
    pipeline.push_back(std::make_unique<FsmUnreachable>());
    return pipeline;
}

int run_fsm_pipeline(const FsmPipeline &pipeline, FsmMachine &machine, const AST::Node::Ptr &anchor)
{
    for(const auto &step : pipeline) {
        step->run(machine);
        const std::string problem = machine.check();
        if(!problem.empty()) {
            LOG_ERROR_N(anchor) << "the FSM transformation '" << step->name()
                                << "' broke the machine: " << problem
                                << " — please report this input";
            return 1;
        }
    }
    return 0;
}

} // namespace Transformations
} // namespace Passes
} // namespace Veriparse
