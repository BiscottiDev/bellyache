#include "Tip.h"

#include "Belly/BellyPad.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogTip);

class FTipModule final : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override { BellyPad::Start(); }
	virtual void ShutdownModule() override { BellyPad::Stop(); }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FTipModule, Tip, "Bellyache");