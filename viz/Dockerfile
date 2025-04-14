FROM python:3.13-slim

ENV PYTHONDONTWRITEBYTECODE=1
ENV PYTHONUNBUFFERED=1

ENV DEBUG=false
ENV REDIS_HOST=redis

WORKDIR /app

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

RUN --mount=type=cache,target=/root/.cache/pip \
    --mount=type=bind,source=requirements.txt,target=requirements.txt \
    python -m pip install -r requirements.txt gunicorn


# Copy application files
COPY --chown=appuser:appuser . .
RUN mv ./instances / && \
    mkdir -p /out && \
    chown appuser:appuser /out

USER appuser

EXPOSE 8052

CMD ["gunicorn", "--bind", "0.0.0.0:8052", "--workers", "4", "main:server"]
