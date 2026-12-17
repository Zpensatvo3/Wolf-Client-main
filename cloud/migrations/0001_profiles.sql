CREATE TABLE profiles (
  owner TEXT PRIMARY KEY NOT NULL,
  revision INTEGER NOT NULL DEFAULT 1,
  body TEXT NOT NULL CHECK(json_valid(body)),
  updated INTEGER NOT NULL DEFAULT (unixepoch())
);
CREATE TABLE shares (
  code TEXT PRIMARY KEY NOT NULL,
  owner TEXT NOT NULL REFERENCES profiles(owner) ON DELETE CASCADE,
  config_id INTEGER NOT NULL,
  UNIQUE(owner, config_id)
);
-- A deleted or replaced config must never inherit an old public link.
CREATE TRIGGER invalidate_shares AFTER UPDATE OF body ON profiles
BEGIN
  DELETE FROM shares WHERE owner = NEW.owner AND NOT EXISTS (
    SELECT 1 FROM json_each(OLD.body,'$.configs') a JOIN json_each(NEW.body,'$.configs') b
    ON a.value=b.value WHERE json_extract(a.value,'$.id')=shares.config_id
  );
END;
