FROM python:3.13-slim

ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

ENV DEBUG=false
ENV REDIS_HOST=redis

WORKDIR /app

# uv for dependency management
COPY --from=ghcr.io/astral-sh/uv:latest /uv /uvx /usr/local/bin/

# Create non-root user
ARG UID=10001
RUN adduser \
    --disabled-password \
    --gecos "" \
    --home "/nonexistent" \
    --shell "/sbin/nologin" \
    --no-create-home \
    --uid "${UID}" \
    appuser

# Dependencies (cached layer)
COPY --chown=appuser:appuser pyproject.toml uv.lock ./
RUN --mount=type=cache,target=/root/.cache/uv \
    uv sync --frozen --no-install-project

# Application files
COPY --chown=appuser:appuser . .
RUN mv ./instances / && \
    mkdir -p /out && \
    chown appuser:appuser /out
RUN --mount=type=cache,target=/root/.cache/uv \
    uv sync --frozen

USER appuser

EXPOSE 8052

CMD ["uv", "run", "--frozen", "gunicorn", "--bind", "0.0.0.0:8052", "--workers", "4", "main:server"]
