import os

from flask_caching import Cache
from dash import Dash

cache = Cache()


def init_cache(app: Dash, debug: bool) -> Cache:
    """Initialize the cache with the Flask app."""
    if debug:
        config = {"CACHE_TYPE": "SimpleCache"}
    else:
        config = {
            "CACHE_TYPE": "redis",
            "CACHE_REDIS_URL": f"redis://{os.environ.get('REDIS_HOST', 'localhost')}:{os.environ.get('REDIS_PORT', '6379')}",
        }
    cache.init_app(app.server, config=config)
    cache.clear()
    return cache
