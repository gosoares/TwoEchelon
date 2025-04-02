import os

from flask_caching import Cache

cache = Cache(
    config={
        "CACHE_TYPE": "redis",
        "CACHE_REDIS_URL": f"redis://{os.environ.get('REDIS_HOST', 'localhost')}:{os.environ.get('REDIS_PORT', '6379')}",
    }
)
