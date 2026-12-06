# Guild Bank Manager

An AzerothCore module that extends **mod-playerbots** with automated guild bank management for Playerbots.

## Features

- Automatic guild bank item deposits and withdrawals
- Independent deposit and withdrawal controls
- Multiple configurable guild bank tabs
- Per-tab item filters and preferred destination tabs
- Item quality, class, subclass, and entry filters
- Smart item exchanges and equipment upgrades
- Optional support for alternate bots
- Guild bank need and want requests
- Optional guild chat notifications
- Guild contribution ledger
- Gold sharing
- Guild repairs
- Grey item cleanup

## Requirements

- AzerothCore
- mod-playerbots installed and enabled
- Playerbots database

This module extends mod-playerbots without requiring users to replace its original source code.

## Installation

1. Clone this repository into your AzerothCore `modules` directory:

   ```bash
   cd modules
   git clone https://github.com/hazzon/mod-guild-bank-manager.git
2. Reconfigure and build AzerothCore with the module enabled.
3. Copy the settings from conf/mod_guild_bank_manager.conf.dist into your existing Playerbots configuration file. Do not replace your existing configuration.
4. Apply the SQL update to your Playerbots database:

   data/sql/db-playerbot/updates/2026_12_04_00_playerbots_guild_bank_exchange.sql
5. Restart your worldserver.
Configuration
Enable the feature:
AiPlayerbot.GuildBank.Enabled = 1


See conf/mod_guild_bank_manager.conf.dist for all available settings.
Database
The SQL update creates the optional guild contribution ledger and adds guild bank chat messages to ai_playerbot_texts.

Apply it to the Playerbots database, not the World or Characters database.
License
GNU General Public License v2.
