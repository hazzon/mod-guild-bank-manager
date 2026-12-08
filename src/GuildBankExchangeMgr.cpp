/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "GuildBankExchangeMgr.h"
#include "AiObjectContext.h"
#include "Bag.h"
#include "CharacterCache.h"
#include "ChatHelper.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "GuildScript.h"
#include "Item.h"
#include "ItemUsageValue.h"
#include "Log.h"
#include "LootMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "PlayerbotAI.h"
#include "PlayerbotTextMgr.h"
#include "PlayerbotsDatabase.h"
#include "Playerbots.h"
#include "Random.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "WorldSession.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <sstream>
#include <vector>

namespace
{
    constexpr char GUILD_BANK_SETTING[] = "mod_playerbots_guild_bank_exchange";

    bool IsGuildBankEnabledFor(Player* bot)
    {
        return bot &&
            (!bot->GetPlayerSetting(GUILD_BANK_SETTING, 5).IsEnabled() ||
             bot->GetPlayerSetting(GUILD_BANK_SETTING, 0).IsEnabled());
    }

    bool IsGuildBankDepositEnabledFor(Player* bot, bool globalEnabled)
    {
        return bot && IsGuildBankEnabledFor(bot) &&
            (bot->GetPlayerSetting(GUILD_BANK_SETTING, 3).IsEnabled()
                ? bot->GetPlayerSetting(GUILD_BANK_SETTING, 1).IsEnabled()
                : globalEnabled);
    }

    bool IsGuildBankWithdrawEnabledFor(Player* bot, bool globalEnabled)
    {
        return bot && IsGuildBankEnabledFor(bot) &&
            (bot->GetPlayerSetting(GUILD_BANK_SETTING, 4).IsEnabled()
                ? bot->GetPlayerSetting(GUILD_BANK_SETTING, 2).IsEnabled()
                : globalEnabled);
    }
}
std::vector<uint8> GuildBankExchangeMgr::GetPlayerTabs(Player* bot, bool deposit) const
{
    std::vector<uint8> tabs;
    if (!bot)
        return tabs;

    uint32 overrideIndex = deposit ? 6 : 7;
    uint32 firstIndex = deposit ? 10 : 18;

    if (!bot->GetPlayerSetting("mod_playerbots_guild_bank_exchange", overrideIndex).IsEnabled())
        return deposit ? config.depositTabs : config.withdrawTabs;

    for (uint8 tab = 0; tab < GUILD_BANK_MAX_TABS; ++tab)
        if (bot->GetPlayerSetting("mod_playerbots_guild_bank_exchange", firstIndex + tab).IsEnabled())
            tabs.push_back(tab);

    return tabs;
}

void GuildBankExchangeMgr::LoadConfig()
{
    config.enabled = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.Enabled", false);
    config.minInterval = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.MinInterval", 3600);
    config.maxInterval = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.MaxInterval", 7200);
    config.chance = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.Chance", 50);
    config.tab = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.Tab", 0);
    config.depositEnabled = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.Deposit.Enabled", config.enabled);
    config.withdrawEnabled = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.Withdraw.Enabled", config.enabled);

    auto parseTabs = [](std::string const& value, std::vector<uint8>& tabs)
    {
        std::stringstream stream(value);
        std::string token;
        while (std::getline(stream, token, ','))
        {
            uint32 tab = uint32(std::strtoul(token.c_str(), nullptr, 10));
            if (tab < GUILD_BANK_MAX_TABS && std::find(tabs.begin(), tabs.end(), uint8(tab)) == tabs.end())
                tabs.push_back(uint8(tab));
        }
    };

    auto parseValues = [](std::string const& value, std::vector<uint32>& values)
   {
       std::stringstream stream(value);
       std::string token;
       while (std::getline(stream, token, ','))
       {
           uint32 number = uint32(std::strtoul(token.c_str(), nullptr, 10));
           if (std::find(values.begin(), values.end(), number) == values.end())
               values.push_back(number);
       }
   };

   config.tabRules.clear();
   for (uint8 tab = 0; tab < GUILD_BANK_MAX_TABS; ++tab)
   {
       std::string prefix = "AiPlayerbot.GuildBank.Tab." + std::to_string(tab) + ".";
       GuildBankTabRule rule;
       rule.tab = tab;
       rule.preferredTab = sConfigMgr->GetOption<int32>(prefix + "PreferredTab", -1);

       parseValues(sConfigMgr->GetOption<std::string>(prefix + "ItemClasses", ""), rule.itemClasses);
       parseValues(sConfigMgr->GetOption<std::string>(prefix + "Subclasses", ""), rule.itemSubclasses);
       parseValues(sConfigMgr->GetOption<std::string>(prefix + "Qualities", ""), rule.qualities);
       parseValues(sConfigMgr->GetOption<std::string>(prefix + "IncludeEntries", ""), rule.includeEntries);
       parseValues(sConfigMgr->GetOption<std::string>(prefix + "ExcludeEntries", ""), rule.excludeEntries);

       if (!rule.itemClasses.empty() || !rule.itemSubclasses.empty() || !rule.qualities.empty() ||
           !rule.includeEntries.empty() || !rule.excludeEntries.empty() || rule.preferredTab >= 0)
           config.tabRules.push_back(std::move(rule));
   }
   std::string defaultTab = std::to_string(config.tab);
    parseTabs(sConfigMgr->GetOption<std::string>("AiPlayerbot.GuildBank.Deposit.Tabs", defaultTab), config.depositTabs);
    parseTabs(sConfigMgr->GetOption<std::string>("AiPlayerbot.GuildBank.Withdraw.Tabs", defaultTab), config.withdrawTabs);

    if (config.depositTabs.empty())
        config.depositTabs.push_back(uint8(config.tab));
    if (config.withdrawTabs.empty())
        config.withdrawTabs.push_back(uint8(config.tab));
    config.minQuality = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.MinQuality", 2);
    config.maxQuality = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.MaxQuality", 4);
    config.tradeGoods = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.TradeGoods", true);
    config.armorWeapons = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.ArmorWeapons", true);
    config.preferEmptyChance = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.PreferEmptyChance", 50);
    config.chatChance = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.ChatChance", 30);
    config.altBots = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.AltBots", false);
    config.smartGive = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.SmartGive", false);
    config.smartTakeChance = std::min<uint32>(sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.SmartTakeChance", 0), 100);
    config.equipAfterTake = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.EquipAfterTake", false);
    config.ledger = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.Ledger", false);
    config.needRequests = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.NeedRequests", false);
    config.needDelayMin = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.NeedDelayMin", 60);
    config.needDelayMax = sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.NeedDelayMax", 600);
    config.needUsable = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.NeedUsable", true);
    config.wantChance = std::min<uint32>(sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.WantChance", 0), 100);
    config.goldSharePct = std::min<uint32>(sConfigMgr->GetOption<uint32>("AiPlayerbot.GuildBank.GoldSharePct", 0), 100);
    config.guildRepair = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.GuildRepair", false);
    config.cleanupGreys = sConfigMgr->GetOption<bool>("AiPlayerbot.GuildBank.CleanupGreys", false);

    if (config.maxInterval < config.minInterval)
        config.maxInterval = config.minInterval;
    if (config.tab >= GUILD_BANK_MAX_TABS)
        config.tab = 0;
    if (config.needDelayMax < config.needDelayMin)
        config.needDelayMax = config.needDelayMin;

    // new intervals apply to every bot from the next check
    nextExchange.clear();
    wanting.clear();

    if (config.enabled)
        LOG_INFO("server.loading", "Playerbots guild bank exchange enabled (tab {}, every {}-{} s, chance {}%)",
                 config.tab, config.minInterval, config.maxInterval, config.chance);
}

void GuildBankExchangeMgr::Update(uint32 diff)
{
    if (!config.enabled)
        return;

    checkTimer += diff;
    if (checkTimer < 10 * IN_MILLISECONDS)
        return;
    checkTimer = 0;

    uint32 now = uint32(GameTime::GetGameTime().count());
    ProcessNeeds(now);

    for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
    {
        if (!player || !player->IsInWorld() || !player->GetSession() || !IsGuildBot(player) ||
            !IsGuildBankEnabledFor(player))
            continue;

        // first sight of a bot: start its timer
        auto [itr, inserted] = nextExchange.try_emplace(player->GetGUID().GetCounter(), 0);
        if (inserted || !itr->second)
        {
            itr->second = now + urand(config.minInterval, config.maxInterval);
            continue;
        }

        if (now < itr->second)
            continue;

        itr->second = now + urand(config.minInterval, config.maxInterval);

        if (!player->IsAlive() || player->IsInCombat() || player->IsBeingTeleported())
            continue;

        Guild* guild = sGuildMgr->GetGuildById(player->GetGuildId());
        if (!guild)
            continue;

        ShareGold(player, guild);

        // a bot that asked for an upgrade always looks at the bank on its (shortened) timer
        ObjectGuid::LowType botGuid = player->GetGUID().GetCounter();
        auto want = wanting.find(botGuid);
        bool asked = want != wanting.end() && now < want->second;
        if (want != wanting.end() && !asked)
            wanting.erase(want);

        if (asked || urand(1, 100) <= config.chance)
            Exchange(player);

        if (config.wantChance && !wanting.count(botGuid) && urand(1, 100) <= config.wantChance && AskForUpgrade(player))
        {
            wanting[botGuid] = now + HOUR;
            itr->second = now + urand(10 * MINUTE, 20 * MINUTE);
        }
    }
}

bool GuildBankExchangeMgr::IsGuildBot(Player* player) const
{
    if (!player || !player->GetGuildId())
        return false;

    PlayerbotAI* botAI = GET_PLAYERBOT_AI(player);
    if (!botAI || IsSelfBot(player))
        return false;

    return config.altBots || sRandomPlayerbotMgr.IsRandomBot(player);
}

bool GuildBankExchangeMgr::IsEligible(Player* /*bot*/, Item* item) const
{
    ItemTemplate const* proto = item->GetTemplate();
    if (!proto)
        return false;

    if (item->IsSoulBound() || !item->CanBeTraded() || item->IsNotEmptyBag() || item->IsConjuredConsumable())
        return false;

    if (proto->Class == ITEM_CLASS_QUEST || proto->StartQuest || proto->Bonding == BIND_QUEST_ITEM ||
        proto->Bonding == BIND_QUEST_ITEM1 || proto->Duration > 0)
        return false;

    if (proto->Class == ITEM_CLASS_TRADE_GOODS)
        return config.tradeGoods;

    if (proto->Class == ITEM_CLASS_ARMOR || proto->Class == ITEM_CLASS_WEAPON)
        return config.armorWeapons && proto->Quality >= config.minQuality && proto->Quality <= config.maxQuality;

    return false;
}

GuildBankTabRule const* GuildBankExchangeMgr::GetTabRule(uint8 tab) const
{
    auto itr = std::find_if(config.tabRules.begin(), config.tabRules.end(),
        [tab](GuildBankTabRule const& rule) { return rule.tab == tab; });

    return itr != config.tabRules.end() ? &(*itr) : nullptr;
}

bool GuildBankExchangeMgr::IsEligibleForTab(Player* bot, Item* item, uint8 tab) const
{
    if (!IsEligible(bot, item))
        return false;

    GuildBankTabRule const* rule = GetTabRule(tab);
    if (!rule)
        return true;

    ItemTemplate const* proto = item->GetTemplate();
    if (!proto)
        return false;

    auto contains = [](std::vector<uint32> const& values, uint32 value)
    {
        return std::find(values.begin(), values.end(), value) != values.end();
    };

    if (!rule->itemClasses.empty() && !contains(rule->itemClasses, proto->Class))
        return false;
    if (!rule->itemSubclasses.empty() && !contains(rule->itemSubclasses, proto->SubClass))
        return false;
    if (!rule->qualities.empty() && !contains(rule->qualities, proto->Quality))
        return false;
    if (!rule->includeEntries.empty() && !contains(rule->includeEntries, item->GetEntry()))
        return false;
    if (contains(rule->excludeEntries, item->GetEntry()))
        return false;

    return true;
}
int32 GuildBankExchangeMgr::GetPreferredTab(Player* bot, Item* item) const
{
    if (!bot || !item)
        return -1;

    std::vector<uint8> depositTabs = GetPlayerTabs(bot, true);

    for (GuildBankTabRule const& rule : config.tabRules)
    {
        if (rule.preferredTab < 0 ||
            rule.preferredTab >= GUILD_BANK_MAX_TABS)
            continue;

        if (std::find(depositTabs.begin(), depositTabs.end(), rule.tab) == depositTabs.end())
            continue;

        if (std::find(depositTabs.begin(), depositTabs.end(),
            uint8(rule.preferredTab)) == depositTabs.end())
            continue;

        if (IsEligibleForTab(bot, item, rule.tab))
            return rule.preferredTab;
    }

    return -1;
}
Item* GuildBankExchangeMgr::PickItem(Player* bot) const
{
    std::vector<Item*> items;
    std::vector<Item*> unusable;
    auto consider = [&](Item* item)
    {
        if (!item)
           return;

       bool matchesDepositTab = false;
       for (uint8 tab : GetPlayerTabs(bot, true))
           if (IsEligibleForTab(bot, item, tab))
           {
               matchesDepositTab = true;
               break;
           }

       if (!matchesDepositTab)
            return;

        items.push_back(item);
        ItemTemplate const* proto = item->GetTemplate();
        if (config.smartGive && (proto->Class == ITEM_CLASS_ARMOR || proto->Class == ITEM_CLASS_WEAPON) &&
            bot->CanUseItem(proto) != EQUIP_ERR_OK)
            unusable.push_back(item);
    };

    // bags only: backpack + equipped bags (never equipped items, bank or keyring)
    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        consider(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        if (Bag* pBag = bot->GetBagByPos(bag))
        {
            for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                consider(pBag->GetItemByPos(uint8(slot)));
        }
    }

    std::vector<Item*> const& pool = unusable.empty() ? items : unusable;
    if (pool.empty())
        return nullptr;

    return pool[urand(0, pool.size() - 1)];
}

std::vector<GuildBankSlotItem> GuildBankExchangeMgr::ReadTab(uint32 guildId, uint8 tab) const
{
    // the core keeps bank tabs private; guild_bank_item is written on every move
    std::vector<GuildBankSlotItem> slots;
    QueryResult result = CharacterDatabase.Query(
        "SELECT b.SlotId, i.itemEntry, i.randomPropertyId FROM guild_bank_item b JOIN item_instance i ON i.guid = "
        "b.item_guid WHERE b.guildid = {} AND b.TabId = {}",
        guildId, tab);
    if (!result)
        return slots;

    do
    {
        Field* fields = result->Fetch();
        slots.push_back({fields[0].Get<uint8>(), fields[1].Get<uint32>(), int32(fields[2].Get<int16>())});
    } while (result->NextRow());

    return slots;
}

bool GuildBankExchangeMgr::IsUpgrade(Player* bot, uint32 entry, int32 randomPropertyId) const
{
    PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
    if (!botAI)
        return false;

    // the value the stock auto-equip uses (EquipAction::SelectInventoryItemsToEquip), but only a real
    // upgrade for the bot's spec: EQUIP / REPLACE, never BAD_EQUIP
    std::string param = std::to_string(entry);
    if (randomPropertyId != 0)
        param += "," + std::to_string(randomPropertyId);

    ItemUsage usage = botAI->GetAiObjectContext()->GetValue<ItemUsage>("item upgrade", param)->Get();
    return usage == ITEM_USAGE_EQUIP || usage == ITEM_USAGE_REPLACE;
}

int32 GuildBankExchangeMgr::PickUpgradeSlot(Player* bot, std::vector<GuildBankSlotItem> const& slots) const
{
    std::vector<uint8> upgrades;
    for (GuildBankSlotItem const& slot : slots)
    {
        ItemTemplate const* proto = sObjectMgr->GetItemTemplate(slot.entry);
        if (!proto || (proto->Class != ITEM_CLASS_ARMOR && proto->Class != ITEM_CLASS_WEAPON))
            continue;

        if (IsUpgrade(bot, slot.entry, slot.randomPropertyId))
            upgrades.push_back(slot.slot);
    }

    if (upgrades.empty())
        return -1;

    return upgrades[urand(0, upgrades.size() - 1)];
}

bool GuildBankExchangeMgr::Exchange(Player* bot)
{
    if (!bot || !IsGuildBankEnabledFor(bot))
        return false;

    bool canDeposit = IsGuildBankDepositEnabledFor(bot, config.depositEnabled);
    bool canWithdraw = IsGuildBankWithdrawEnabledFor(bot, config.withdrawEnabled);
    if (!canDeposit && !canWithdraw)
        return false;

    Guild* guild = sGuildMgr->GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    ObjectGuid::LowType botGuid = bot->GetGUID().GetCounter();
    bool asked = wanting.count(botGuid) > 0;

    // Withdrawal-only mode: take an actual upgrade from any permitted tab.
    if (!canDeposit)
    {
        for (uint8 tab : GetPlayerTabs(bot, false))
        {
            if (tab >= GUILD_BANK_MAX_TABS ||
                !guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_VIEW_TAB))
                continue;

            std::vector<GuildBankSlotItem> bankItems = ReadTab(guild->GetId(), tab);
            int32 target = PickUpgradeSlot(bot, bankItems);
            if (target < 0)
                continue;

            auto found = std::find_if(bankItems.begin(), bankItems.end(),
                [target](GuildBankSlotItem const& entry) { return entry.slot == uint8(target); });
            if (found == bankItems.end())
                continue;

            uint32 before = bot->GetItemCount(found->entry);
            guild->SwapItemsWithInventory(bot, true, tab, uint8(target), NULL_BAG, NULL_SLOT, 0);

            if (bot->GetItemCount(found->entry) <= before)
                continue;

            LOG_INFO("playerbots", "Guild bank exchange: {} withdrew upgrade {} (guild {}, tab {})",
                bot->GetName(), found->entry, guild->GetId(), tab);

            if (config.equipAfterTake)
                if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot))
                    botAI->DoSpecificAction("equip upgrades packet action", Event(), true);

            if (asked)
            {
                wanting.erase(botGuid);
                ThankDepositor(bot, found->entry);
            }

            return true;
        }

        return false;
    }

    Item* item = PickItem(bot);
    if (!item)
        return false;

    ObjectGuid itemGuid = item->GetGUID();
    uint32 givenEntry = item->GetEntry();
    uint8 bag = item->GetBagSlot();
    uint8 slot = item->GetSlot();

    bool moved = false;
    bool smart = false;
    uint8 usedTab = 0;
    Item* after = nullptr;
bool attemptSmartTake = asked ||
    (config.smartTakeChance && urand(1, 100) <= config.smartTakeChance);

std::vector<uint8> orderedTabs = GetPlayerTabs(bot, true);
int32 preferredTab = GetPreferredTab(bot, item);

if (preferredTab >= 0)
{
    auto preferred = std::find(orderedTabs.begin(), orderedTabs.end(), uint8(preferredTab));
    if (preferred != orderedTabs.end())
        std::rotate(orderedTabs.begin(), preferred, preferred + 1);
}

for (uint8 tab : orderedTabs)
    {
        if (tab >= GUILD_BANK_MAX_TABS ||
            !guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_DEPOSIT_ITEM))
            continue;

            if (!IsEligibleForTab(bot, item, tab))
                continue;

        bool tabCanWithdraw = canWithdraw &&
            guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_VIEW_TAB);

        int32 target = -1;
        if (tabCanWithdraw && attemptSmartTake)
            target = PickUpgradeSlot(bot, ReadTab(guild->GetId(), tab));

        bool freeSlot = !tabCanWithdraw ||
            (target < 0 && urand(1, 100) <= config.preferEmptyChance);

        uint8 bankSlot = target >= 0 ? uint8(target) :
            (freeSlot ? uint8(NULL_SLOT) : uint8(urand(0, GUILD_BANK_MAX_SLOTS - 1)));

        guild->SwapItemsWithInventory(bot, false, tab, bankSlot, bag, slot, 0);
        after = bot->GetItemByPos(bag, slot);

        if (after && after->GetGUID() == itemGuid && bankSlot != NULL_SLOT)
        {
            guild->SwapItemsWithInventory(bot, false, tab, NULL_SLOT, bag, slot, 0);
            after = bot->GetItemByPos(bag, slot);
        }

        if (!after || after->GetGUID() != itemGuid)
        {
            moved = true;
            smart = target >= 0;
            usedTab = tab;
            break;
        }
    }

    if (!moved)
    {
        if (config.cleanupGreys)
            TakeGrey(bot, guild);
        return false;
    }

    uint32 independentTakenEntry = 0;

    // Search withdrawal tabs independently when the deposited tab had no upgrade.
    if (canWithdraw && attemptSmartTake && !smart)
    {
        for (uint8 tab : GetPlayerTabs(bot, false))
        {
            if (tab >= GUILD_BANK_MAX_TABS ||
                !guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_VIEW_TAB))
                continue;

            std::vector<GuildBankSlotItem> bankItems = ReadTab(guild->GetId(), tab);
            int32 target = PickUpgradeSlot(bot, bankItems);
            if (target < 0)
                continue;

            auto found = std::find_if(bankItems.begin(), bankItems.end(),
                [target](GuildBankSlotItem const& entry) { return entry.slot == uint8(target); });
            if (found == bankItems.end())
                continue;

            uint32 before = bot->GetItemCount(found->entry);
            guild->SwapItemsWithInventory(bot, true, tab, uint8(target), NULL_BAG, NULL_SLOT, 0);

            if (bot->GetItemCount(found->entry) <= before)
                continue;

            independentTakenEntry = found->entry;
            LOG_INFO("playerbots", "Guild bank exchange: {} withdrew upgrade {} from independent tab {}",
                bot->GetName(), independentTakenEntry, tab);
            break;
        }
    }

    uint32 takenEntry = independentTakenEntry ? independentTakenEntry : (after ? after->GetEntry() : 0);
    bool equipped = false;

    if (independentTakenEntry || (after && takenEntry &&
        IsUpgrade(bot, takenEntry, after->GetItemRandomPropertyId())))
    {
        if (config.equipAfterTake)
        {
            if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot))
                botAI->DoSpecificAction("equip upgrades packet action", Event(), true);
        }

        if (asked)
        {
            wanting.erase(botGuid);
            ThankDepositor(bot, takenEntry);
        }
    }

    LOG_INFO("playerbots", "Guild bank exchange: {} gave {} took {} equipped={} smart={} (guild {}, tab {})",
        bot->GetName(), givenEntry, takenEntry, equipped ? 1 : 0, smart ? 1 : 0,
        guild->GetId(), usedTab);

    Announce(bot, givenEntry, takenEntry);
    return true;
}
bool GuildBankExchangeMgr::TakeGrey(Player* bot, Guild* guild)
{
    if (!bot || !guild || !IsGuildBankWithdrawEnabledFor(bot, config.withdrawEnabled))
        return false;

    for (uint8 tab : GetPlayerTabs(bot, false))
    {
        if (tab >= GUILD_BANK_MAX_TABS ||
            !guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_VIEW_TAB))
            continue;

        for (GuildBankSlotItem const& slot : ReadTab(guild->GetId(), tab))
        {
            ItemTemplate const* proto = sObjectMgr->GetItemTemplate(slot.entry);
            if (!proto || proto->Quality != ITEM_QUALITY_POOR)
                continue;

            uint32 before = bot->GetItemCount(slot.entry);
            guild->SwapItemsWithInventory(bot, true, tab, slot.slot, NULL_BAG, NULL_SLOT, 0);

            if (bot->GetItemCount(slot.entry) <= before)
                continue;

            LOG_INFO("playerbots", "Guild bank exchange: {} took grey {} out of a full tab (guild {}, tab {})",
                bot->GetName(), slot.entry, guild->GetId(), tab);
            return true;
        }
    }

    return false;
}
void GuildBankExchangeMgr::ShareGold(Player* bot, Guild* guild)
{
    if (!config.goldSharePct)
        return;

    uint32 copper = 0;
    {
        std::lock_guard<std::mutex> lock(goldLock);
        auto itr = goldPending.find(bot->GetGUID().GetCounter());
        if (itr == goldPending.end() || itr->second < 100)
            return;

        copper = uint32(std::min<uint64>(itr->second / 100, MAX_MONEY_AMOUNT));
        itr->second -= uint64(copper) * 100;
    }

    if (!bot->HasEnoughMoney(copper))
        return;

    guild->HandleMemberDepositMoney(bot->GetSession(), copper);
    LOG_INFO("playerbots", "Guild bank exchange: {} shared {} copper (guild {})", bot->GetName(), copper, guild->GetId());
}

void GuildBankExchangeMgr::OnLootMoney(Player* bot, uint32 gold)
{
    if (!config.enabled || !config.goldSharePct || !gold || !IsGuildBot(bot))
        return;

    std::lock_guard<std::mutex> lock(goldLock);
    goldPending[bot->GetGUID().GetCounter()] += uint64(gold) * config.goldSharePct;
}

bool GuildBankExchangeMgr::AskForUpgrade(Player* bot)
{
    static std::pair<uint8, char const*> const slots[] = {
        {EQUIPMENT_SLOT_HEAD, "helm"},      {EQUIPMENT_SLOT_SHOULDERS, "shoulders"}, {EQUIPMENT_SLOT_CHEST, "chest"},
        {EQUIPMENT_SLOT_WAIST, "belt"},     {EQUIPMENT_SLOT_LEGS, "legs"},           {EQUIPMENT_SLOT_FEET, "boots"},
        {EQUIPMENT_SLOT_WRISTS, "bracers"}, {EQUIPMENT_SLOT_HANDS, "gloves"},        {EQUIPMENT_SLOT_BACK, "cloak"},
        {EQUIPMENT_SLOT_MAINHAND, "weapon"}};

    // weakest equipped piece (lowest item level); empty slots are skipped (the bot may not use them)
    char const* weakest = nullptr;
    uint32 lowest = UINT32_MAX;
    for (auto const& [slot, name] : slots)
    {
        Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!item || !item->GetTemplate())
            continue;

        if (item->GetTemplate()->ItemLevel < lowest)
        {
            lowest = item->GetTemplate()->ItemLevel;
            weakest = name;
        }
    }

    if (!weakest)
        return false;

    static char const* const classes[] = {"",       "warrior", "paladin", "hunter",  "rogue", "priest",
                                          "death knight", "shaman", "mage", "warlock", "",      "druid"};
    uint8 cls = bot->getClass();
    std::string className = cls < std::size(classes) ? classes[cls] : "";

    Say(bot, "guild_bank_want", "Anyone have a better %slot for a level %level %class? I'll check the guild bank.",
        {{"%slot", weakest}, {"%level", std::to_string(bot->GetLevel())}, {"%class", className}});
    LOG_INFO("playerbots", "Guild bank exchange: {} asked for a {} (guild {})", bot->GetName(), weakest,
             bot->GetGuildId());
    return true;
}

void GuildBankExchangeMgr::ThankDepositor(Player* bot, uint32 entry)
{
    ObjectGuid::LowType depositor = 0;
    {
        std::lock_guard<std::mutex> lock(depositorLock);
        auto itr = lastDepositor.find((uint64(bot->GetGuildId()) << 32) | entry);
        if (itr != lastDepositor.end())
            depositor = itr->second;
    }

    ItemTemplate const* proto = sObjectMgr->GetItemTemplate(entry);
    std::string name;
    if (!proto || !depositor || depositor == bot->GetGUID().GetCounter() ||
        !sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(depositor), name))
        return;

    Say(bot, "guild_bank_thanks", "Thanks for the %item, %name!",
        {{"%item", ChatHelper::FormatItem(proto)}, {"%name", name}});
}

void GuildBankExchangeMgr::Say(Player* bot, std::string const& name, std::string const& defaultText,
                               std::map<std::string, std::string> placeholders) const
{
    Guild* guild = sGuildMgr->GetGuildById(bot->GetGuildId());
    if (!guild)
        return;

    std::string msg = PlayerbotTextMgr::instance().GetBotTextOrDefault(name, defaultText, placeholders);
    if (!msg.empty())
        guild->BroadcastToGuild(bot->GetSession(), false, msg, LANG_UNIVERSAL);
}

void GuildBankExchangeMgr::OnBankEvent(Guild* guild, uint8 eventType, ObjectGuid::LowType playerGuid,
                                       uint32 itemOrMoney, uint16 count)
{
    if (!config.enabled || !guild || !playerGuid)
        return;

    if (eventType == GUILD_BANK_LOG_DEPOSIT_ITEM)
    {
        std::lock_guard<std::mutex> lock(depositorLock);
        lastDepositor[(uint64(guild->GetId()) << 32) | itemOrMoney] = playerGuid;
    }

    if (!config.ledger)
        return;

    uint32 itemsIn = 0, itemsOut = 0, goldIn = 0, goldOut = 0, repairOut = 0;
    switch (eventType)
    {
        case GUILD_BANK_LOG_DEPOSIT_ITEM:
            itemsIn = count;
            break;
        case GUILD_BANK_LOG_WITHDRAW_ITEM:
            itemsOut = count;
            break;
        case GUILD_BANK_LOG_DEPOSIT_MONEY:
            goldIn = itemOrMoney;
            break;
        case GUILD_BANK_LOG_WITHDRAW_MONEY:
            goldOut = itemOrMoney;
            break;
        case GUILD_BANK_LOG_REPAIR_MONEY:
            repairOut = itemOrMoney;
            break;
        default:
            return;
    }

    PlayerbotsDatabase.Execute(
        "INSERT INTO playerbots_guild_ledger (guildid, guid, items_in, items_out, gold_in, gold_out, repair_out) "
        "VALUES ({}, {}, {}, {}, {}, {}, {}) ON DUPLICATE KEY UPDATE items_in = items_in + {}, items_out = items_out + "
        "{}, gold_in = gold_in + {}, gold_out = gold_out + {}, repair_out = repair_out + {}",
        guild->GetId(), playerGuid, itemsIn, itemsOut, goldIn, goldOut, repairOut, itemsIn, itemsOut, goldIn, goldOut,
        repairOut);
}

void GuildBankExchangeMgr::OnGuildChat(Player* player, std::string const& msg)
{
    if (!config.enabled || !config.needRequests || !player || !player->GetGuildId() || msg.size() < 4)
        return;

    std::string lower = msg.substr(0, 4);
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower != "need")
        return;

    uint32 now = uint32(GameTime::GetGameTime().count());
    for (uint32 entry : ChatHelper::parseItems(msg))
        needs.push_back({now + urand(config.needDelayMin, config.needDelayMax), player->GetGuildId(), entry,
                         player->GetGUID().GetCounter()});
}

void GuildBankExchangeMgr::ProcessNeeds(uint32 now)
{
    if (needs.empty())
        return;

    auto split = std::stable_partition(needs.begin(), needs.end(), [now](NeedRequest const& r) { return r.due > now; });
    std::vector<NeedRequest> due(split, needs.end());
    needs.erase(split, needs.end());

    for (NeedRequest const& request : due)
    {
        // every online guild bot that carries the item in its bags (never equipped / bank)
        std::vector<std::pair<Player*, Item*>> holders;
        for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
        {
            if (!player || !player->IsInWorld() || player->GetGuildId() != request.guildId ||
                player->GetGUID().GetCounter() == request.requester || !IsGuildBot(player) || !player->IsAlive() ||
                player->IsInCombat() || player->IsBeingTeleported())
                continue;

            auto consider = [&](Item* item)
            {
                if (!item || item->GetEntry() != request.entry || item->IsSoulBound() || !item->CanBeTraded() ||
                    item->IsNotEmptyBag())
                    return false;
                if (!config.needUsable && IsUpgrade(player, item->GetEntry(), item->GetItemRandomPropertyId()))
                    return false;
                holders.push_back({player, item});
                return true;
            };

            bool found = false;
            for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END && !found; ++slot)
                found = consider(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

            for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END && !found; ++bag)
                if (Bag* pBag = player->GetBagByPos(bag))
                    for (uint32 slot = 0; slot < pBag->GetBagSize() && !found; ++slot)
                        found = consider(pBag->GetItemByPos(uint8(slot)));
        }

        if (holders.empty())
            continue;

        auto [bot, item] = holders[urand(0, holders.size() - 1)];
        ItemTemplate const* proto = item->GetTemplate();
        if (!IsGuildBankDepositEnabledFor(bot, config.depositEnabled) || !DepositItem(bot, item))
            continue;

        std::string name;
        sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(request.requester), name);
        LOG_INFO("playerbots", "Guild bank exchange: {} deposited {} for a need request by {} (guild {})",
                 bot->GetName(), request.entry, name, request.guildId);
        Say(bot, "guild_bank_need", "Put %item in the guild bank for %name.",
            {{"%item", ChatHelper::FormatItem(proto)}, {"%name", name}});
    }
}

void GuildBankExchangeMgr::OnWhisper(Player* player, Player* receiver, std::string const& msg)
{
    if (!config.enabled || !config.ledger || !player || !receiver || !GET_PLAYERBOT_AI(receiver) ||
        !receiver->GetGuildId() || receiver->GetGuildId() != player->GetGuildId())
        return;

    std::string lower = msg;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower != "ledger")
        return;

    QueryResult result = PlayerbotsDatabase.Query(
        "SELECT guid, items_in, items_out, gold_in, gold_out, repair_out FROM playerbots_guild_ledger "
        "WHERE guildid = {} ORDER BY items_in + items_out DESC LIMIT 5",
        receiver->GetGuildId());
    if (!result)
    {
        receiver->Whisper("The guild ledger is empty.", LANG_UNIVERSAL, player);
        return;
    }

    receiver->Whisper("Guild ledger (items in / out, gold in / out / repairs):", LANG_UNIVERSAL, player);
    do
    {
        Field* fields = result->Fetch();
        std::string name;
        if (!sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(fields[0].Get<uint32>()),
                                                     name))
            name = "?";

        std::ostringstream out;
        out << name << ": " << fields[1].Get<uint32>() << " / " << fields[2].Get<uint32>() << ", "
            << ChatHelper::formatMoney(uint32(std::min<uint64>(fields[3].Get<uint64>(), MAX_MONEY_AMOUNT))) << " / "
            << ChatHelper::formatMoney(uint32(std::min<uint64>(fields[4].Get<uint64>(), MAX_MONEY_AMOUNT))) << " / "
            << ChatHelper::formatMoney(uint32(std::min<uint64>(fields[5].Get<uint64>(), MAX_MONEY_AMOUNT)));
        receiver->Whisper(out.str(), LANG_UNIVERSAL, player);
    } while (result->NextRow());
}

bool GuildBankExchangeMgr::DepositItem(Player* bot, Item* item)
{
    if (!config.enabled || !IsGuildBankDepositEnabledFor(bot, config.depositEnabled) || !item)
        return false;

    Guild* guild = sGuildMgr->GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    ObjectGuid itemGuid = item->GetGUID();
    uint8 bag = item->GetBagSlot();
    uint8 slot = item->GetSlot();

    std::vector<uint8> orderedTabs = GetPlayerTabs(bot, true);
int32 preferredTab = GetPreferredTab(bot, item);

if (preferredTab >= 0)
{
    auto preferred = std::find(orderedTabs.begin(), orderedTabs.end(), uint8(preferredTab));
    if (preferred != orderedTabs.end())
        std::rotate(orderedTabs.begin(), preferred, preferred + 1);
}

for (uint8 tab : orderedTabs)
    {
        if (tab >= GUILD_BANK_MAX_TABS ||
            !guild->MemberHasTabRights(bot->GetGUID(), tab, GUILD_BANK_RIGHT_DEPOSIT_ITEM))
            continue;

            if (!IsEligibleForTab(bot, item, tab))
                continue;

        guild->SwapItemsWithInventory(bot, false, tab, NULL_SLOT, bag, slot, 0);

        Item* after = bot->GetItemByPos(bag, slot);
        if (!after || after->GetGUID() != itemGuid)
            return true;
    }

    return false;
}
void GuildBankExchangeMgr::Announce(Player* bot, uint32 givenEntry, uint32 takenEntry) const
{
    if (!config.chatChance || urand(1, 100) > config.chatChance)
        return;

    ItemTemplate const* given = sObjectMgr->GetItemTemplate(givenEntry);
    if (!given)
        return;

    if (ItemTemplate const* taken = takenEntry ? sObjectMgr->GetItemTemplate(takenEntry) : nullptr)
        Say(bot, "guild_bank_swap", "Swapped %item for %other in the guild bank, thanks!",
            {{"%item", ChatHelper::FormatItem(given)}, {"%other", ChatHelper::FormatItem(taken)}});
    else
        Say(bot, "guild_bank_deposit", "Dropped off %item in the guild bank.", {{"%item", ChatHelper::FormatItem(given)}});
}

class PlayerbotsGuildBankExchangeWorldScript : public WorldScript
{
public:
    PlayerbotsGuildBankExchangeWorldScript()
        : WorldScript("PlayerbotsGuildBankExchangeWorldScript", {WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_UPDATE})
    {
    }

    void OnAfterConfigLoad(bool /*reload*/) override { sGuildBankExchangeMgr.LoadConfig(); }

    void OnUpdate(uint32 diff) override { sGuildBankExchangeMgr.Update(diff); }
};

class PlayerbotsGuildBankExchangePlayerScript : public PlayerScript
{
public:
    PlayerbotsGuildBankExchangePlayerScript()
        : PlayerScript("PlayerbotsGuildBankExchangePlayerScript",
                       {PLAYERHOOK_ON_BEFORE_LOOT_MONEY, PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT,
                        PLAYERHOOK_CAN_PLAYER_USE_GUILD_CHAT})
    {
    }

    using PlayerScript::OnPlayerCanUseChat;  // keep the base overloads visible

    // map thread
    void OnPlayerBeforeLootMoney(Player* player, Loot* loot) override
    {
        if (loot)
            sGuildBankExchangeMgr.OnLootMoney(player, loot->gold);
    }

    // CMSG_MESSAGECHAT is PROCESS_THREADUNSAFE: world thread
    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 /*lang*/, std::string& msg, Player* receiver) override
    {
        if (type == CHAT_MSG_WHISPER)
            sGuildBankExchangeMgr.OnWhisper(player, receiver, msg);
        return true;
    }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 /*lang*/, std::string& msg, Guild* /*guild*/) override
    {
        if (type == CHAT_MSG_GUILD)
            sGuildBankExchangeMgr.OnGuildChat(player, msg);
        return true;
    }
};

class PlayerbotsGuildBankExchangeGuildScript : public GuildScript
{
public:
    PlayerbotsGuildBankExchangeGuildScript() : GuildScript("PlayerbotsGuildBankExchangeGuildScript", {GUILDHOOK_ON_BANK_EVENT})
    {
    }

    void OnBankEvent(Guild* guild, uint8 eventType, uint8 /*tabId*/, ObjectGuid::LowType playerGuid, uint32 itemOrMoney,
                     uint16 itemStackCount, uint8 /*destTabId*/) override
    {
        sGuildBankExchangeMgr.OnBankEvent(guild, eventType, playerGuid, itemOrMoney, itemStackCount);
    }
};

void AddGuildBankManagerScripts()
{
    new PlayerbotsGuildBankExchangeWorldScript();
    new PlayerbotsGuildBankExchangePlayerScript();
    new PlayerbotsGuildBankExchangeGuildScript();
}
