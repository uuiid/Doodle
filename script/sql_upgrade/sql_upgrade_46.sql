-- user_version: 47

ALTER TABLE "person" ADD COLUMN "remaining_inference_tokens" INTEGER DEFAULT 500000;
