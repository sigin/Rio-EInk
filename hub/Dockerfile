FROM python:3.12-slim
ENV PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1 RIO_DATA=/data
WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt && groupadd -g 10001 rio && useradd -u 10001 -g rio -M -s /usr/sbin/nologin rio && mkdir /data && chown rio:rio /data
COPY app.py .
COPY static ./static
USER 10001:10001
EXPOSE 8787
CMD ["uvicorn","app:app","--host","0.0.0.0","--port","8787","--no-access-log"]
