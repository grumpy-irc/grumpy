-- This file updates the schema to version 4

ALTER TABLE networks
    ADD COLUMN "encoding" INTEGER DEFAULT 0 NOT NULL;

UPDATE meta SET value = '4' WHERE key = 'version';

