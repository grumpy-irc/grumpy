-- This file updates the schema to version 2

ALTER TABLE public.networks
    ADD COLUMN encoding numeric DEFAULT 0 NOT NULL;

UPDATE meta SET value = '2' WHERE key = 'version';

