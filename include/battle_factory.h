#ifndef GUARD_BATTLE_FACTORY_H
#define GUARD_BATTLE_FACTORY_H

void CallBattleFactoryFunction(void);
bool8 InBattleFactory(void);
u8 GetFactoryMonFixedIV(struct FacilityMonGenerator *generator, u32 trainerId);
u16 GetFactoryMonId(struct FacilityMonGenerator *generator, u32 rentalIndex);
void PickFactoryBrainFacilityMons(u8 monCount);
u8 GetNumPastRentalsRank(u8 battleMode, enum FrontierLevelMode lvlMode);
u64 GetAiScriptsInBattleFactory(void);

void FactoryGenerateInitialRentalMons(void);

#endif // GUARD_BATTLE_FACTORY_H
