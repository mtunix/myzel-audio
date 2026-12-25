#include "dsp/models/ModelFactory.h"

#include "dsp/models/console/ConsoleModel.h"
#include "dsp/models/inductor/InductorModel.h"
#include "dsp/models/mastering/MasteringModel.h"
#include "dsp/models/passive/PassiveModel.h"
#include "dsp/models/proportional/ProportionalModel.h"

namespace viridian::dsp
{

std::unique_ptr<EqModel> createModel (Model m)
{
    switch (m)
    {
        case Model::passive:
            return std::make_unique<PassiveModel>();
        case Model::console:
            return std::make_unique<ConsoleModel>();
        case Model::inductor:
            return std::make_unique<InductorModel>();
        case Model::proportional:
            return std::make_unique<ProportionalModel>();
        case Model::mastering:
            return std::make_unique<MasteringModel>();
    }
    return std::make_unique<ConsoleModel>();
}

} // namespace viridian::dsp
