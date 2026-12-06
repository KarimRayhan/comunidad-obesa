FROM python:3.12-slim
WORKDIR /app
COPY server.py accounts.py ./
ENV PYTHONUNBUFFERED=1 BIND=0.0.0.0 HTTP_PORT=8080 ASSETS=/assets
USER 65534:65534
CMD ["python","server.py"]
