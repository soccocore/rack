#include "plugin.hpp"

rack::Plugin* pluginInstance;

void init(rack::Plugin* plugin) {
    pluginInstance = plugin;
    plugin->addModel(modelOtonalCantus);
    plugin->addModel(modelOtonalQuantizer);
    plugin->addModel(modelOtonalRegisters);
    plugin->addModel(modelOtonalHarmony);
    plugin->addModel(modelMotive);
    plugin->addModel(modelStrings);
}
