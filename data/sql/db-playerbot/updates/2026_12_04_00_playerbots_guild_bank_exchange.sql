-- Guild Bank Exchange: member contribution ledger
CREATE TABLE IF NOT EXISTS `playerbots_guild_ledger` (
  `guildid` INT UNSIGNED NOT NULL,
  `guid` INT UNSIGNED NOT NULL COMMENT 'character guid',
  `items_in` INT UNSIGNED NOT NULL DEFAULT 0,
  `items_out` INT UNSIGNED NOT NULL DEFAULT 0,
  `gold_in` BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper',
  `gold_out` BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper',
  `repair_out` BIGINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'copper',
  PRIMARY KEY (`guildid`, `guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;

-- Guild Bank Exchange chat messages
DELETE FROM `ai_playerbot_texts`
WHERE `name` IN (
  'guild_bank_deposit',
  'guild_bank_swap',
  'guild_bank_need',
  'guild_bank_want',
  'guild_bank_thanks'
);

INSERT INTO `ai_playerbot_texts`
(`name`, `text`, `say_type`, `reply_type`,
 `text_loc1`, `text_loc2`, `text_loc3`, `text_loc4`,
 `text_loc5`, `text_loc6`, `text_loc7`, `text_loc8`)
VALUES
('guild_bank_deposit', 'Dropped off %item in the guild bank.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_deposit', 'Left %item in the guild bank if anyone wants it.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_swap', 'Swapped %item for %other in the guild bank, thanks!', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_swap', 'Traded %item for %other at the guild bank.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_need', 'Put %item in the guild bank for %name.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_need', '%name, I had a spare %item, it is in the guild bank now.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_want', 'Anyone have a better %slot for a level %level %class? I''ll check the guild bank.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_want', 'Still looking for a %slot upgrade (level %level %class), guild bank works.', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_thanks', 'Thanks for the %item, %name!', 0, 0, '', '', '', '', '', '', '', ''),
('guild_bank_thanks', 'Got the %item from the bank, much appreciated %name.', 0, 0, '', '', '', '', '', '', '', '');