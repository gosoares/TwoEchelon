import os
import logging
import redis

from flask_caching import Cache
from dash import Dash

cache = Cache()


def init_cache(app: Dash, debug: bool) -> bool:
    """
    Initialize the cache with the Flask app.

    When REDIS_HOST is set (e.g. docker-compose), uses Redis as the cache
    backend and a Redis lock to ensure only one worker clears the cache and
    triggers preload. Returns True if this worker acquired the lock and
    should preload, False otherwise.

    When REDIS_HOST is unset (local runs), falls back to an in-process
    SimpleCache: there is a single worker, so the lock is unnecessary and
    this worker should always preload.
    """
    redis_host = os.environ.get("REDIS_HOST")

    if redis_host is None:
        logging.info("REDIS_HOST unset: using local SimpleCache (single worker).")
        cache.init_app(
            app.server,
            config={
                "CACHE_TYPE": "SimpleCache",
                "CACHE_DEFAULT_TIMEOUT": 86400,  # Explicitly set long timeout (1 day)
            },
        )
        return True

    redis_port = int(os.environ.get("REDIS_PORT", "6379"))
    config = {
        "CACHE_TYPE": "redis",
        "CACHE_REDIS_URL": f"redis://{redis_host}:{redis_port}",
        "CACHE_DEFAULT_TIMEOUT": 86400,  # Explicitly set long timeout (1 day)
    }
    try:
        # Connect directly to Redis for locking
        redis_client = redis.Redis(
            host=redis_host, port=redis_port, decode_responses=True
        )
        redis_client.ping()  # Check connection

        # Attempt to acquire the lock
        lock_acquired = redis_client.set("cache_init_lock", "locked", nx=True, ex=60)

        cache.init_app(app.server, config=config)
        if lock_acquired:
            logging.info(f"Worker {os.getpid()} acquired cache initialization lock.")
            return True

    except redis.exceptions.ConnectionError as e:
        logging.error(f"Redis connection error during cache init: {e}", exc_info=True)

    return False
