#include "plugin.hpp"

Plugin* pluginInstance;

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelMovements);
	p->addModel(modelMovementsExpander);
	p->addModel(modelGuthan);
	p->addModel(modelEndebyrdnes);
	p->addModel(modelEndebyrdnesExpander);
	p->addModel(modelHearm);
	p->addModel(modelHearmExpander);
	p->addModel(modelResonans);
	p->addModel(modelBlandan);
	p->addModel(modelBrecan);
	p->addModel(modelSnaed);
	p->addModel(modelSwearm);
	p->addModel(modelStilk);
	p->addModel(modelDraen);
	p->addModel(modelFolm);
	p->addModel(modelFolmExpander);
	p->addModel(modelBede);
	p->addModel(modelWanian);
	p->addModel(modelStefn);
	p->addModel(modelStede);
	p->addModel(modelBrosnian);
	p->addModel(modelEft);
	p->addModel(modelScraef);
	p->addModel(modelWeder);
	p->addModel(modelWederExpander);
	p->addModel(modelAethm);
	p->addModel(modelWindhearpe);
	p->addModel(modelWoh);
	p->addModel(modelBelhring);
	p->addModel(modelTid);
	p->addModel(modelWrixl);
	p->addModel(modelRyne);
	p->addModel(modelGrund);
	p->addModel(modelSalm);
	p->addModel(modelPiob);
	p->addModel(modelSkiddaw);
	p->addModel(modelSweng);
	p->addModel(modelSith);
	p->addModel(modelSife);
}
