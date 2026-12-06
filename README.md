# Guild Bank Manager

An AzerothCore module that adds automated guild bank management to **mod-playerbots**.

Playerbots can automatically deposit eligible items, withdraw useful equipment, exchange items with the guild bank, respond to item requests, and contribute gold.

## Features

- Automatic item deposits and withdrawals.
- Independent deposit and withdrawal settings.
- Support for all six guild bank tabs.
- Per-tab item class, subclass, and quality filters.
- Item entry whitelist and blacklist.
- Smart equipment exchange and upgrade selection.
- Guild chat item requests and notifications.
- Guild contribution ledger.
- Optional gold sharing, guild repairs, and grey-item cleanup.
- Support for Random Playerbots and optional alternate bots.

## Requirements

- AzerothCore (Wrath of the Lich King).
- `mod-playerbots`.
- Playerbots database.

## Installation

1. Navigate to your AzerothCore `modules` directory.
2. Clone this repository:

```bash
git clone https://github.com/hazzon/mod-guild-bank-manager.git
```

3. Reconfigure and rebuild AzerothCore.
4. Copy the configuration template:

```text
modules/mod-guild-bank-manager/conf/mod_guild_bank_manager.conf.dist
```

To the WorldServer configuration directory:

```text
configs/modules/mod_guild_bank_manager.conf
```

5. Enable the module:

```ini
AiPlayerbot.GuildBank.Enabled = 1
```

6. Restart WorldServer.

**Important:** The module uses its own configuration file. Do not put its settings in `playerbots.conf` or `worldserver.conf`.

The included Playerbots database SQL update is handled by the normal AzerothCore module database update process.

## Configuration

All settings use the prefix:

```ini
AiPlayerbot.GuildBank.
```

### General Settings

| Setting | Description |
|---|---|
| `Enabled` | Master switch for the module. |
| `MinInterval` | Minimum exchange interval in seconds. |
| `MaxInterval` | Maximum exchange interval in seconds. |
| `Chance` | Percentage chance to perform an exchange. |
| `AltBots` | Include alternate bots. |

### Deposit and Withdrawal

| Setting | Description |
|---|---|
| `Deposit.Enabled` | Enable or disable deposits. |
| `Withdraw.Enabled` | Enable or disable withdrawals. |
| `Deposit.Tabs` | Tabs used for deposits. |
| `Withdraw.Tabs` | Tabs used for withdrawals. |
| `Tab` | Fallback tab when a tab list is empty. |

Guild bank tab IDs:

| ID | Tab |
|---:|---|
| 0 | First tab |
| 1 | Second tab |
| 2 | Third tab |
| 3 | Fourth tab |
| 4 | Fifth tab |
| 5 | Sixth tab |

Example:

```ini
AiPlayerbot.GuildBank.Deposit.Enabled = 1
AiPlayerbot.GuildBank.Withdraw.Enabled = 1

AiPlayerbot.GuildBank.Deposit.Tabs = 0,1,2
AiPlayerbot.GuildBank.Withdraw.Tabs = 0,1
```

Deposit and withdrawal tabs are configured independently.

### Item Filters

| Setting | Description |
|---|---|
| `MinQuality` | Minimum item quality for armor and weapons. |
| `MaxQuality` | Maximum item quality for armor and weapons. |
| `TradeGoods` | Allow Trade Goods. |
| `ArmorWeapons` | Allow Armor and Weapons. |

Supported base item classes:

| Item Class ID | Item Type |
|---:|---|
| `2` | Weapon |
| `4` | Armor |
| `7` | Trade Goods |

#### Item Subclass IDs

Subclass IDs depend on the item class.

**Weapons â€” Class 2**

| ID | Type |
|---:|---|
| 0 | One-Handed Axe |
| 1 | Two-Handed Axe |
| 2 | Bow |
| 3 | Gun |
| 4 | One-Handed Mace |
| 5 | Two-Handed Mace |
| 6 | Polearm |
| 7 | One-Handed Sword |
| 8 | Two-Handed Sword |
| 10 | Staff |
| 13 | Fist Weapon |
| 15 | Dagger |
| 16 | Thrown |
| 18 | Crossbow |
| 19 | Wand |
| 20 | Fishing Pole |

**Armor â€” Class 4**

| ID | Type |
|---:|---|
| 0 | Miscellaneous |
| 1 | Cloth |
| 2 | Leather |
| 3 | Mail |
| 4 | Plate |
| 6 | Shield |
| 7 | Libram |
| 8 | Idol |
| 9 | Totem |
| 10 | Sigil |

**Trade Goods â€” Class 7**

| ID | Type |
|---:|---|
| 0 | Trade Goods |
| 1 | Parts |
| 2 | Explosives |
| 3 | Devices |
| 4 | Jewelcrafting |
| 5 | Cloth |
| 6 | Leather |
| 7 | Metal & Stone |
| 8 | Meat |
| 9 | Herb |
| 10 | Elemental |
| 11 | Other |
| 12 | Enchanting |
| 13 | Materials |
| 14 | Armor Enchantment |
| 15 | Weapon Enchantment |

#### Item Quality IDs

| ID | Quality |
|---:|---|
| 0 | Poor |
| 1 | Common |
| 2 | Uncommon |
| 3 | Rare |
| 4 | Epic |
| 5 | Legendary |
| 6 | Artifact |
| 7 | Heirloom |

Example:

```ini
AiPlayerbot.GuildBank.MinQuality = 2
AiPlayerbot.GuildBank.MaxQuality = 4

AiPlayerbot.GuildBank.TradeGoods = 1
AiPlayerbot.GuildBank.ArmorWeapons = 1
```

### Per-Tab Filters

Each guild bank tab can have independent item filters.

Replace `X` with the tab ID (`0â€“5`).

| Setting | Description |
|---|---|
| `Tab.X.ItemClasses` | Allowed item classes. |
| `Tab.X.Subclasses` | Allowed subclasses. |
| `Tab.X.Qualities` | Allowed item qualities. |
| `Tab.X.IncludeEntries` | Optional item entry whitelist. |
| `Tab.X.ExcludeEntries` | Item entry blacklist. |
| `Tab.X.PreferredTab` | Preferred destination tab (`-1` means no preference). |

Example:

```ini
# Tab 0: Trade Goods
AiPlayerbot.GuildBank.Tab.0.ItemClasses = 7

# Tab 1: Armor and Weapons
AiPlayerbot.GuildBank.Tab.1.ItemClasses = 2,4
AiPlayerbot.GuildBank.Tab.1.Qualities = 2,3,4

# Exclude specific items
AiPlayerbot.GuildBank.Tab.0.ExcludeEntries = 6948,17031
```

Only Trade Goods, Armor, and Weapons are currently supported by the base automatic exchange eligibility. Per-tab filters further restrict eligible items; they do not enable unsupported item classes.

### Exchange Behavior

| Setting | Description |
|---|---|
| `PreferEmptyChance` | Chance to prefer empty bank slots. |
| `SmartGive` | Prioritize depositing armor and weapons the bot cannot use. |
| `SmartTakeChance` | Chance to target equipment upgrades from the bank. |
| `EquipAfterTake` | Equip acquired upgrades using Playerbot equipment behavior. |
| `ChatChance` | Chance to announce an exchange in guild chat. |

### Guild Features

| Setting | Description |
|---|---|
| `Ledger` | Enable contribution tracking. |
| `NeedRequests` | Enable guild item requests using `need <item link>`. |
| `NeedDelayMin` | Minimum response delay in seconds. |
| `NeedDelayMax` | Maximum response delay in seconds. |
| `NeedUsable` | Allow bots to provide items they could use themselves. |
| `WantChance` | Chance for bots to request equipment upgrades. |
| `GoldSharePct` | Percentage of looted money contributed to the guild. |
| `GuildRepair` | Enable guild bank repairs. |
| `CleanupGreys` | Allow grey-item cleanup when a bank tab is full. |

## Example Configuration

A basic setup using two tabs:

```ini
AiPlayerbot.GuildBank.Enabled = 1

AiPlayerbot.GuildBank.MinInterval = 3600
AiPlayerbot.GuildBank.MaxInterval = 7200
AiPlayerbot.GuildBank.Chance = 50

AiPlayerbot.GuildBank.Deposit.Enabled = 1
AiPlayerbot.GuildBank.Withdraw.Enabled = 1

AiPlayerbot.GuildBank.Deposit.Tabs = 0,1
AiPlayerbot.GuildBank.Withdraw.Tabs = 0,1

AiPlayerbot.GuildBank.MinQuality = 2
AiPlayerbot.GuildBank.MaxQuality = 4

AiPlayerbot.GuildBank.TradeGoods = 1
AiPlayerbot.GuildBank.ArmorWeapons = 1

AiPlayerbot.GuildBank.SmartGive = 1
AiPlayerbot.GuildBank.SmartTakeChance = 50
AiPlayerbot.GuildBank.EquipAfterTake = 1
```

## Database

The module includes SQL updates for the Playerbots database.

The updates provide the required guild bank ledger table and default guild bank chat messages.

The normal AzerothCore module database update system handles the SQL update.

## Troubleshooting

**Configuration file not found**

Check that this file exists:

```text
configs/modules/mod_guild_bank_manager.conf
```

**Bots are not depositing or withdrawing**

Check:

- The module is enabled.
- The bot belongs to a guild.
- The configured bank tabs exist.
- The bot's guild rank has the required bank permissions.
- Deposit and withdrawal settings are enabled.
- The item passes the configured filters.

**No equipment upgrades are withdrawn**

Check that the bank contains usable upgrades and that `SmartTakeChance` is enabled.

## Credits and Acknowledgments

This project was inspired by the Guild Bank Exchange concept documented in the [AzerothCore 3.3.5 Field Notes](https://github.com/astrangedaytoday15-dev/azerothcore-335-field-notes/tree/main/playerbots-guild-bank-exchange) by **astrangedaytoday15-dev**.

The original work provided the initial design and feature reference. This repository expands that concept into a standalone AzerothCore module with additional configuration, multi-tab support, independent deposit and withdrawal controls, and guild bank management features.

## License

MIT License. See the LICENSE file.
