#include "BackroomsGameInstance.h"

void UBackroomsGameInstance::RequestSkipStartMenuOnce()
{
	bSkipStartMenuOnce = true;
}

bool UBackroomsGameInstance::ConsumeSkipStartMenuOnce()
{
	const bool bResult = bSkipStartMenuOnce;
	bSkipStartMenuOnce = false;
	return bResult;
}
