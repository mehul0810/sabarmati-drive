#include "RiverfrontLifeProfile.h"
#include "RiverfrontProfileSlot.h"

#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMutex.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Internationalization.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"

#if PLATFORM_MAC
FString RiverfrontMacSaveDirectory();
#endif

#define LOCTEXT_NAMESPACE "SabarmatiLife"

namespace
{
// The source launcher and the packaged app can open the same profile simultaneously.
UE::FPlatformSystemWideMutex LockWriter()
{
    // Unreal places named Mac locks in its settings folder. A fresh offline installation
    // can reach its first profile creation before any other engine system creates it.
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    Files.CreateDirectoryTree(FPlatformProcess::ApplicationSettingsDir());
    return UE::FPlatformSystemWideMutex(TEXT("SabarmatiDrive-ProfileWriter"), FTimespan::FromMilliseconds(50));
}
const FName StarterOutfit(TEXT("cotton-sand"));

FName& GarmentInSlot(URiverfrontLocalProfile& Profile, ERiverfrontWearSlot Slot)
{
    switch (Slot)
    {
    case ERiverfrontWearSlot::Top: return Profile.EquippedOutfit;
    case ERiverfrontWearSlot::Bottom: return Profile.EquippedBottom;
    case ERiverfrontWearSlot::InnerTop: return Profile.EquippedInnerTop;
    case ERiverfrontWearSlot::InnerBottom: return Profile.EquippedInnerBottom;
    case ERiverfrontWearSlot::Shoes: return Profile.EquippedShoes;
    case ERiverfrontWearSlot::Socks: return Profile.EquippedSocks;
    default: return Profile.EquippedAccessory;
    }
}

URiverfrontLocalProfile* Supported(URiverfrontLocalProfile* Profile)
{
    if (!IsValid(Profile) || URiverfrontLocalProfile::CleanDisplayName(Profile->DisplayName).IsEmpty())
    {
        return nullptr;
    }
    return (Profile->Schema >= 1 && Profile->Schema <= URiverfrontLocalProfile::CurrentSchema) ? Profile : nullptr;
}

void AddOriginalInnerwear(URiverfrontLocalProfile& Profile)
{
    Profile.OwnedItems.AddUnique(RiverfrontLife::Briefs);
    Profile.OwnedItems.AddUnique(RiverfrontLife::SportsBra);
    Profile.EquippedInnerTop=RiverfrontLife::SportsBra;
    Profile.EquippedInnerBottom=RiverfrontLife::Briefs;
}

void AddOriginalFootwear(URiverfrontLocalProfile& Profile)
{
    Profile.EquippedShoes=RiverfrontLife::StreetShoes;
    Profile.EquippedSocks=RiverfrontLife::CottonSocks;
    Profile.OwnedItems.AddUnique(Profile.EquippedShoes);
    Profile.OwnedItems.AddUnique(Profile.EquippedSocks);
}

void StartLife(URiverfrontLocalProfile& Profile)
{
    Profile.CashRupees = 100000;
    Profile.BankRupees = 500000;
    Profile.OwnedItems = { StarterOutfit, RiverfrontLife::StarterBottom };
    Profile.EquippedBottom = RiverfrontLife::StarterBottom;
    Profile.EquippedOutfit = StarterOutfit;
    AddOriginalInnerwear(Profile);
    AddOriginalFootwear(Profile);
    Profile.Schema = URiverfrontLocalProfile::CurrentSchema;
}

void UpgradeWardrobe(URiverfrontLocalProfile& Profile)
{
    if (Profile.Schema == 1) StartLife(Profile);
    else if (Profile.Schema == 2)
    {
        Profile.OwnedItems.AddUnique(RiverfrontLife::StarterBottom);
        Profile.EquippedBottom = RiverfrontLife::StarterBottom;
        Profile.Schema = 3;
    }
    if (Profile.Schema==3)
    {
        AddOriginalInnerwear(Profile);
        Profile.Schema=4;
    }
    if (Profile.Schema==4)
    {
        AddOriginalFootwear(Profile);
        Profile.Schema=URiverfrontLocalProfile::CurrentSchema;
    }
}

FText Update(const FString& Slot, TFunctionRef<FText(URiverfrontLocalProfile&)> Change)
{
    const auto Lock = LockWriter();
    if (!Lock.IsValid())
    {
        return LOCTEXT("Busy", "Your profile is busy. Try again.");
    }
    const FRiverfrontProfileSlot Storage = FRiverfrontProfileSlot::ForLaunch(Slot);
    URiverfrontLocalProfile* Profile = Storage.Read();
    if (!Profile)
    {
        return LOCTEXT("CouldNotRead", "Could not open your local profile.");
    }
    UpgradeWardrobe(*Profile);
    FText Problem = Change(*Profile);
    if (!Problem.IsEmpty())
    {
        return Problem;
    }
    return Storage.Write(*Profile) ? FText::GetEmpty() : LOCTEXT("CouldNotWrite", "Could not save these changes.");
}

FText Price(int32 Rupees)
{
    return FText::AsNumber(Rupees, nullptr, FInternationalization::Get().GetCulture(TEXT("en-IN")));
}

void ApplyClock(URiverfrontLocalProfile& Profile, FRiverfrontClockState Clock)
{
    Profile.GameMinute = FMath::Max(Profile.GameMinute, Clock.Minute);
    Profile.bClockRunning = Clock.bRunning;
}

const FRiverfrontWearable* CatalogItem(const TArray<FRiverfrontWearable>& Items, FName Id)
{
    return Items.FindByPredicate([Id](const FRiverfrontWearable& Item)
    {
        return Item.Id == Id && Item.PriceRupees >= 0;
    });
}
}

const FRiverfrontWearable* RiverfrontLife::FindItem(FName Id)
{
    if (const auto* Item = CatalogItem(Catalog(), Id)) return Item;
    return CatalogItem(PartnerCatalog(), Id);
}

bool RiverfrontLife::IsPullover(FName Id)
{
    const auto* Item=FindItem(Id);
    return Item && (Item->Cut==ERiverfrontGarmentCut::Kurta || Item->Cut==ERiverfrontGarmentCut::CrewTee ||
        Item->Cut==ERiverfrontGarmentCut::FineKnit || Item->Slot==ERiverfrontWearSlot::InnerTop);
}

FName RiverfrontLife::FittedItem(FName Id, ERiverfrontGender Gender)
{
    const auto* Item=FindItem(Id);
    return Item && Item->Fits(Gender) ? Id : NAME_None;
}

const TArray<FRiverfrontWearable>& RiverfrontLife::Catalog()
{
    return GetDefault<URiverfrontWardrobeCatalog>()->Items;
}

const TArray<FRiverfrontWearable>& RiverfrontLife::PartnerCatalog()
{
    return GetDefault<URiverfrontWardrobeCatalog>()->PartnerItems;
}

FRiverfrontProfileSlot FRiverfrontProfileSlot::ForLaunch(const FString& Slot)
{
#if PLATFORM_MAC
    FString UserDir;
    if (Slot == TEXT("SabarmatiPlayerProfileV1") &&
        !FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir))
    {
        return { Slot, RiverfrontMacSaveDirectory() };
    }
#endif
    return { Slot, {} };
}

bool FRiverfrontProfileSlot::Exists() const
{
    if (DirectSaveDirectory.IsSet())
    {
        const FString& Directory = DirectSaveDirectory.GetValue();
        if (Directory.IsEmpty() ||
            FPlatformFileManager::Get().GetPlatformFile().FileExists(*(Directory / (Name + TEXT(".sav"))))) return true;
    }
    return UGameplayStatics::DoesSaveGameExist(Name, 0);
}

URiverfrontLocalProfile* FRiverfrontProfileSlot::Read(bool* bFromLegacyDirectory) const
{
    if (bFromLegacyDirectory) *bFromLegacyDirectory = false;
    URiverfrontLocalProfile* Profile = nullptr;
    if (DirectSaveDirectory.IsSet())
    {
        const FString& Directory = DirectSaveDirectory.GetValue();
        if (Directory.IsEmpty()) return nullptr;
        const FString Canonical = Directory / (Name + TEXT(".sav"));
        if (FPlatformFileManager::Get().GetPlatformFile().FileExists(*Canonical))
        {
            TArray<uint8> Bytes;
            if (!FFileHelper::LoadFileToArray(Bytes, *Canonical)) return nullptr;
            Profile = Cast<URiverfrontLocalProfile>(UGameplayStatics::LoadGameFromMemory(Bytes));
            return Supported(Profile);
        }
        if (bFromLegacyDirectory) *bFromLegacyDirectory = true;
    }
    Profile = Cast<URiverfrontLocalProfile>(UGameplayStatics::LoadGameFromSlot(Name, 0));
    return Supported(Profile);
}

bool FRiverfrontProfileSlot::Write(URiverfrontLocalProfile& Profile) const
{
    const FString Directory = DirectSaveDirectory.Get(FPaths::ProjectSavedDir() / TEXT("SaveGames"));
    if (Directory.IsEmpty()) return false;
    const FString Pending = Name + TEXT(".pending");
    const FString PendingFile = Directory / (Pending + TEXT(".sav"));
    const FString FinalFile = Directory / (Name + TEXT(".sav"));
    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    bool bStaged;
    if (DirectSaveDirectory.IsSet())
    {
        TArray<uint8> Bytes;
        bStaged = Files.CreateDirectoryTree(*Directory) &&
            UGameplayStatics::SaveGameToMemory(&Profile, Bytes) && FFileHelper::SaveArrayToFile(Bytes, *PendingFile);
    }
    else
    {
        bStaged = UGameplayStatics::SaveGameToSlot(&Profile, Pending, 0);
    }
    // Both Mac entry points use the same writer lock and publish complete Unreal saves by rename.
    if (bStaged && Files.MoveFile(*FinalFile, *PendingFile)) return true;
    Files.DeleteFile(*PendingFile);
    return false;
}

bool RiverfrontLife::Exists(const FString& Slot)
{
    return FRiverfrontProfileSlot::ForLaunch(Slot).Exists();
}

URiverfrontLocalProfile* FRiverfrontProfileSlot::Load() const
{
    bool bFromLegacy = false;
    URiverfrontLocalProfile* Profile = Read(&bFromLegacy);
    if (!Profile || (!bFromLegacy && Profile->Schema == URiverfrontLocalProfile::CurrentSchema)) return Profile;
    // Check again under the writer lock. Another launch can migrate or spend money between reads.
    const auto Lock = LockWriter();
    if (!Lock.IsValid()) return nullptr;
    Profile = Read(&bFromLegacy);
    if (Profile && (bFromLegacy || Profile->Schema < URiverfrontLocalProfile::CurrentSchema))
    {
        UpgradeWardrobe(*Profile);
        if (!Write(*Profile)) return nullptr;
    }
    return Profile;
}

URiverfrontLocalProfile* RiverfrontLife::Load(const FString& Slot)
{
    return FRiverfrontProfileSlot::ForLaunch(Slot).Load();
}

bool RiverfrontLife::Create(const FString& Slot, const FString& DisplayName, ERiverfrontGender Gender)
{
    const FString CleanName = URiverfrontLocalProfile::CleanDisplayName(DisplayName);
    const auto Lock = LockWriter();
    const FRiverfrontProfileSlot Storage = FRiverfrontProfileSlot::ForLaunch(Slot);
    if (CleanName.IsEmpty() || (Gender != ERiverfrontGender::Male && Gender != ERiverfrontGender::Female) ||
        !Lock.IsValid() || Storage.Exists())
    {
        return false;
    }
    auto* Profile = CastChecked<URiverfrontLocalProfile>(
        UGameplayStatics::CreateSaveGameObject(URiverfrontLocalProfile::StaticClass()));
    Profile->DisplayName = CleanName;
    Profile->AvatarGender = Gender;
    StartLife(*Profile);
    return Storage.Write(*Profile);
}

bool RiverfrontLife::MergeExploration(const FString& Slot, const FString& DisplayName, const TArray<FName>& Visits, float BestTime)
{
    return Update(Slot, [&](URiverfrontLocalProfile& Profile)
    {
        if (URiverfrontLocalProfile::CleanDisplayName(Profile.DisplayName) != DisplayName)
        {
            return LOCTEXT("WrongProfile", "This profile belongs to a different player.");
        }
        for (const FName Site : Visits) Profile.VisitedSites.AddUnique(Site);
        if (BestTime > 0.f && (Profile.BestRiverRunSeconds <= 0.f || BestTime < Profile.BestRiverRunSeconds))
        {
            Profile.BestRiverRunSeconds = BestTime;
        }
        return FText::GetEmpty();
    }).IsEmpty();
}

FText RiverfrontLife::Buy(const FString& Slot, FName Id, bool bPayFromBank)
{
    const FRiverfrontWearable* Item = CatalogItem(Catalog(), Id);
    if (!Item) return LOCTEXT("UnknownItem", "This item is unavailable.");
    return Update(Slot, [&](URiverfrontLocalProfile& Profile)
    {
        if (!Item->Fits(Profile.AvatarGender)) return LOCTEXT("InnerFit", "This garment is fitted to the female avatar.");
        if (!Profile.OwnedItems.Contains(Id))
        {
            int64& Account = bPayFromBank ? Profile.BankRupees : Profile.CashRupees;
            if (Account < Item->PriceRupees)
            {
                return LOCTEXT("Funds", "Insufficient funds in the selected account.");
            }
            Account -= Item->PriceRupees;
            Profile.OwnedItems.Add(Id);
            const FText Format = bPayFromBank
                ? LOCTEXT("BankPurchase", "{0} · ₹{1} paid from bank")
                : LOCTEXT("CashPurchase", "{0} · ₹{1} paid in cash");
            Profile.LastReceipt = FText::Format(Format, FText::FromString(Item->Label), Price(Item->PriceRupees)).ToString();
        }
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::BuyForPartner(const FString& Slot, FName Id, bool bPayFromBank)
{
    const auto* Item = CatalogItem(PartnerCatalog(), Id);
    if (!Item || Item->Slot != ERiverfrontWearSlot::Top) return LOCTEXT("PartnerUnavailable", "That partner garment is unavailable.");
    return Update(Slot, [&](URiverfrontLocalProfile& Profile)
    {
        const ERiverfrontGender Fit = Profile.AvatarGender==ERiverfrontGender::Female ? ERiverfrontGender::Male : ERiverfrontGender::Female;
        if (!Item->Fits(Fit)) return LOCTEXT("PartnerFit", "Sutra does not have this item in your partner’s fit.");
        if (!Profile.PartnerOwnedItems.Contains(Id))
        {
            int64& Account = bPayFromBank ? Profile.BankRupees : Profile.CashRupees;
            if (Account < Item->PriceRupees) return LOCTEXT("PartnerFunds", "Insufficient funds in the selected account.");
            Account -= Item->PriceRupees;
            Profile.PartnerOwnedItems.Add(Id);
            Profile.LastReceipt = FText::Format(LOCTEXT("PartnerGiftReceipt", "{0} for your partner · ₹{1}"),
                FText::FromString(Item->Label), Price(Item->PriceRupees)).ToString();
        }
        if (Profile.bPartnerSleepwear)
        {
            auto* Before = PartnerAppearance(Profile);
            for (const auto SlotType : {ERiverfrontWearSlot::Bottom, ERiverfrontWearSlot::Shoes, ERiverfrontWearSlot::Socks})
                Profile.PartnerLayers.Add(SlotType, GarmentInSlot(*Before, SlotType));
        }
        Profile.PartnerTop = Id;
        Profile.PartnerLayers.Add(ERiverfrontWearSlot::Top, Id);
        Profile.bPartnerSleepwear = false;
        return FText::GetEmpty();
    });
}

URiverfrontLocalProfile* RiverfrontLife::PartnerAppearance(const URiverfrontLocalProfile& Player)
{
    auto* Look = NewObject<URiverfrontLocalProfile>();
    const bool bMale = Player.AvatarGender == ERiverfrontGender::Female;
    Look->AvatarGender = bMale ? ERiverfrontGender::Male : ERiverfrontGender::Female;
    Look->AppearanceTone = bMale ? TEXT("umber") : TEXT("warm");
    Look->bCroppedHair = bMale;
    const FName DayTop = bMale ? TEXT("shirt-indigo") : TEXT("tee-jade");
    const FName Gift = FittedItem(Player.PartnerTop, Look->AvatarGender);
    Look->EquippedOutfit = Player.bPartnerSleepwear ? FName(TEXT("tee-ecru")) : Gift.IsNone() ? DayTop : Gift;
    Look->EquippedBottom = Player.bPartnerSleepwear ? TEXT("shorts-chalk") : TEXT("chino-stone");
    Look->EquippedShoes = Player.bPartnerSleepwear ? NAME_None : StreetShoes;
    Look->EquippedSocks = Player.bPartnerSleepwear ? NAME_None : CottonSocks;
    Look->EquippedInnerTop = bMale ? NAME_None : SportsBra;
    Look->EquippedInnerBottom = Briefs;
    Look->OwnedItems = {TEXT("shirt-indigo"), TEXT("tee-jade"), TEXT("tee-ecru"), TEXT("shorts-chalk"), TEXT("chino-stone"), StreetShoes, CottonSocks, Briefs};
    if (!bMale) Look->OwnedItems.Add(SportsBra);
    for (FName Id : Player.PartnerOwnedItems) Look->OwnedItems.AddUnique(Id);
    for (const auto& Layer : Player.PartnerLayers)
    {
        const auto* Item = FindItem(Layer.Value);
        if ((Item && Item->Slot == Layer.Key && Item->Fits(Look->AvatarGender))
            || Layer.Value.IsNone() || (Layer.Key == ERiverfrontWearSlot::Top && Layer.Value == BaseLayer)
            || (Layer.Key == ERiverfrontWearSlot::Bottom && Layer.Value == Underwear))
            GarmentInSlot(*Look, Layer.Key) = Layer.Value;
    }
    Look->HeldWardrobeItem = FittedItem(Player.PartnerHeldItem, Look->AvatarGender);
    return Look;
}

FText RiverfrontLife::DressPartner(const FString& Slot, EDressingAction Action, FName Id)
{
    return Update(Slot, [&](URiverfrontLocalProfile& Player)
    {
        auto* Look = PartnerAppearance(Player);
        const auto* Item = FindItem(Id);
        if (!Item || !Look->OwnedItems.Contains(Id)) return LOCTEXT("PartnerNotOwned", "This item is not in your partner’s wardrobe.");
        const FText Error = TryOn(*Look, Action, Id);
        if (Error.IsEmpty())
        {
            Player.PartnerHeldItem = Look->HeldWardrobeItem;
            if (Action == EDressingAction::TakeOff || Action == EDressingAction::PutOn)
                Player.PartnerLayers.Add(Item->Slot, GarmentInSlot(*Look, Item->Slot));
        }
        return Error;
    });
}

FText RiverfrontLife::SetPartnerSleepwear(const FString& Slot, bool bSleepwear)
{
    return Update(Slot, [bSleepwear](URiverfrontLocalProfile& Profile)
    {
        Profile.bPartnerSleepwear = bSleepwear;
        for (const auto SlotType : {ERiverfrontWearSlot::Top, ERiverfrontWearSlot::Bottom, ERiverfrontWearSlot::Shoes, ERiverfrontWearSlot::Socks})
            Profile.PartnerLayers.Remove(SlotType);
        Profile.PartnerHeldItem = NAME_None;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::RememberPorchSong(const FString& Slot)
{
    return Update(Slot, [](URiverfrontLocalProfile& Profile)
    {
        if (!Profile.bSharedPorchSong) ++Profile.SharedPartnerActivities;
        Profile.bSharedPorchSong=true;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::SetPhoneWallpaper(const FString& Slot, const FString& Photo)
{
    return Update(Slot, [&Photo](URiverfrontLocalProfile& Profile)
    {
        Profile.PhoneWallpaper = Photo;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::SaveFilmBookmark(const FString& Slot, FName Film, int32 Milliseconds)
{
    return Update(Slot, [Film, Milliseconds](URiverfrontLocalProfile& Profile)
    {
        if (Milliseconds > 0) Profile.FilmBookmarks.Add(Film, Milliseconds);
        else Profile.FilmBookmarks.Remove(Film);
        return FText::GetEmpty();
    });
}

FName RiverfrontLife::CoveringItem(ERiverfrontWearSlot Slot,FName Outfit,FName Bottom,FName Shoes)
{
    if (Slot==ERiverfrontWearSlot::Socks) return Shoes;
    if (Slot==ERiverfrontWearSlot::InnerTop && Outfit!=BaseLayer) return Outfit.IsNone() ? StarterOutfit : Outfit;
    if (Slot==ERiverfrontWearSlot::InnerBottom && Bottom!=Underwear) return Bottom.IsNone() ? StarterBottom : Bottom;
    return NAME_None;
}

FText RiverfrontLife::TryOn(URiverfrontLocalProfile& Profile, EDressingAction Action, FName Id)
{
    const auto* Item = FindItem(Id);
    if (!Item) return LOCTEXT("UnknownItem", "This item is unavailable.");
    const bool bTop=Item->Slot==ERiverfrontWearSlot::Top;
    const bool bBottom=Item->Slot==ERiverfrontWearSlot::Bottom;
    if (Action!=EDressingAction::PutBack)
    {
        if (!Item->Fits(Profile.AvatarGender))
            return LOCTEXT("InnerFit", "This garment is fitted to the female avatar.");
        if (const auto* Cover=FindItem(CoveringItem(Item->Slot,Profile.EquippedOutfit,Profile.EquippedBottom,Profile.EquippedShoes)))
            return FText::Format(LOCTEXT("CoveredLayer","Take off {0} first."),FText::FromString(Cover->Label));
    }
    FName& Worn=GarmentInSlot(Profile,Item->Slot);
    if (bTop && Worn.IsNone()) Worn=StarterOutfit;
    const FName Empty=bTop ? BaseLayer : bBottom ? Underwear : NAME_None;
    const bool bSlotEmpty=Worn==Empty || (Item->Slot==ERiverfrontWearSlot::InnerTop && FittedItem(Worn,Profile.AvatarGender).IsNone());
    if (Action==EDressingAction::TakeOff && !Profile.HeldWardrobeItem.IsNone())
        return LOCTEXT("HandsFull", "Put the item in your hand back first.");
    switch (Action)
    {
    case EDressingAction::TakeOff:
        if (Worn != Id) return LOCTEXT("NotWorn", "Select the item you are wearing.");
        Worn = Empty;
        break;
    case EDressingAction::Take:
        if (!Profile.HeldWardrobeItem.IsNone()) return LOCTEXT("HandsFull", "Put the item in your hand back first.");
        if (!bSlotEmpty) return LOCTEXT("SlotOccupied", "Take off the item you are wearing first.");
        Profile.HeldWardrobeItem = Id;
        break;
    case EDressingAction::PutOn:
        if (Profile.HeldWardrobeItem != Id) return LOCTEXT("NotHeld", "Take the item into your hand first.");
        if (!bSlotEmpty) return LOCTEXT("SlotOccupied", "Take off the item you are wearing first.");
        Worn = Id;
        Profile.HeldWardrobeItem = NAME_None;
        break;
    case EDressingAction::PutBack:
        if (Profile.HeldWardrobeItem != Id) return LOCTEXT("NotHeld", "Take the item into your hand first.");
        Profile.HeldWardrobeItem = NAME_None;
        break;
    }
    return FText::GetEmpty();
}

FText RiverfrontLife::Dress(const FString& Slot, EDressingAction Action, FName Id)
{
    return Update(Slot, [&](URiverfrontLocalProfile& Profile)
    {
        if (!Profile.OwnedItems.Contains(Id)) return LOCTEXT("NotOwned", "Purchase this item first.");
        return TryOn(Profile,Action,Id);
    });
}

FText RiverfrontLife::KeepFittingOutfit(const FString& Slot, const URiverfrontLocalProfile& Entered, const URiverfrontLocalProfile& Tried)
{
    return Update(Slot,[&](URiverfrontLocalProfile& Saved)
    {
        if (!Tried.HeldWardrobeItem.IsNone()) return LOCTEXT("FinishFitting","Put down or put on the item in your hand first.");
        using P=URiverfrontLocalProfile;
        FName P::* const Fields[]={&P::EquippedOutfit,&P::EquippedBottom,&P::EquippedInnerTop,&P::EquippedInnerBottom,
            &P::EquippedShoes,&P::EquippedSocks,&P::EquippedAccessory,&P::HeldWardrobeItem};
        if (Saved.AvatarGender!=Entered.AvatarGender) return LOCTEXT("FittingConflict","Your saved outfit changed. Re-enter the fitting room.");
        for (auto Field : Fields)
        {
            if (Saved.*Field!=Entered.*Field) return LOCTEXT("FittingConflict","Your saved outfit changed. Re-enter the fitting room.");
            const FName Id=Tried.*Field;
            if (!Id.IsNone() && Id!=BaseLayer && Id!=Underwear && !Saved.OwnedItems.Contains(Id))
                return FText::Format(LOCTEXT("BuyLoaner","Purchase {0} first."),FText::FromString(FindItem(Id) ? FindItem(Id)->Label : Id.ToString()));
        }
        for (auto Field : Fields) Saved.*Field=Tried.*Field;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::SetAvatarGender(const FString& Slot, ERiverfrontGender Gender)
{
    if (Gender != ERiverfrontGender::Male && Gender != ERiverfrontGender::Female)
        return LOCTEXT("UnknownGender", "That avatar is unavailable.");
    return Update(Slot, [Gender](URiverfrontLocalProfile& Profile)
    {
        Profile.AvatarGender = Gender;
        Profile.HeldWardrobeItem=FittedItem(Profile.HeldWardrobeItem,Gender);
        const auto PartnerGender = Gender==ERiverfrontGender::Female ? ERiverfrontGender::Male : ERiverfrontGender::Female;
        Profile.PartnerHeldItem=FittedItem(Profile.PartnerHeldItem,PartnerGender);
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::SetAppearanceTone(const FString& Slot, FName Tone)
{
    if (!Tone.IsNone() && Tone != TEXT("warm") && Tone != TEXT("umber"))
    {
        return LOCTEXT("UnavailableTone", "This complexion is unavailable.");
    }
    return Update(Slot, [Tone](URiverfrontLocalProfile& Profile)
    {
        Profile.AppearanceTone = Tone;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::SetCroppedHair(const FString& Slot, bool bCropped)
{
    return Update(Slot, [bCropped](URiverfrontLocalProfile& Profile)
    {
        Profile.bCroppedHair = bCropped;
        return FText::GetEmpty();
    });
}

bool RiverfrontLife::SaveCheckpoint(const FString& Slot, FName District, FVector Location, float Yaw, bool bFinishedWakeup,
    TOptional<FRiverfrontClockState> Clock)
{
    if (District.IsNone() || Location.ContainsNaN() || !FMath::IsFinite(Yaw)) return false;
    return Update(Slot, [&](URiverfrontLocalProfile& Profile)
    {
        Profile.CheckpointDistrict = District;
        Profile.CheckpointLocation = Location;
        Profile.CheckpointYaw = FRotator::NormalizeAxis(Yaw);
        Profile.bHasLifeCheckpoint = true;
        Profile.bFirstMorningSeen |= bFinishedWakeup;
        if (Clock.IsSet()) ApplyClock(Profile, Clock.GetValue());
        return FText::GetEmpty();
    }).IsEmpty();
}

FText RiverfrontLife::SaveClock(const FString& Slot, FRiverfrontClockState Clock, bool bBathed)
{
    return Update(Slot, [Clock, bBathed](URiverfrontLocalProfile& Profile)
    {
        ApplyClock(Profile, Clock);
        if (bBathed) Profile.LastBathMinute = Profile.GameMinute;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::StartPrintDelivery(const FString& Slot)
{
    return Update(Slot, [](URiverfrontLocalProfile& Profile)
    {
        if (Profile.CompletedPrintDeliveries > 0) return LOCTEXT("AlreadyDelivered", "This print order has already been delivered.");
        Profile.bPrintDeliveryActive = true;
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::CompletePrintDelivery(const FString& Slot)
{
    return Update(Slot, [](URiverfrontLocalProfile& Profile)
    {
        if (Profile.CompletedPrintDeliveries > 0) return LOCTEXT("AlreadyPaid", "This delivery has already been paid.");
        if (!Profile.bPrintDeliveryActive) return LOCTEXT("NoOrder", "Pick up the order at Kagaz Print House first.");
        Profile.BankRupees += 850;
        ++Profile.CompletedPrintDeliveries;
        Profile.bPrintDeliveryActive = false;
        Profile.LastReceipt = LOCTEXT("DeliveryReceipt", "Kagaz print delivery · ₹850 paid into bank").ToString();
        return FText::GetEmpty();
    });
}

FText RiverfrontLife::RecordPartnerActivity(const FString& Slot)
{
    return Update(Slot, [](URiverfrontLocalProfile& Profile)
    {
        if (Profile.SharedPartnerActivities < MAX_int32) ++Profile.SharedPartnerActivities;
        return FText::GetEmpty();
    });
}

#undef LOCTEXT_NAMESPACE
