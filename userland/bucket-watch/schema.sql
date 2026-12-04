BEGIN;
CREATE TABLE king_bucket_heads (
    scope text PRIMARY KEY,
    seq bigint NOT NULL CHECK (seq >= 0)
);
CREATE TABLE king_bucket_events (
    scope text NOT NULL REFERENCES king_bucket_heads,
    seq bigint NOT NULL CHECK (seq > 0),
    operation uuid NOT NULL,
    object_name text NOT NULL,
    digest text NOT NULL,
    size_bytes integer NOT NULL CHECK (size_bytes >= 0),
    storage_key text NOT NULL,
    PRIMARY KEY (scope, seq),
    UNIQUE (scope, operation)
);
COMMIT;
