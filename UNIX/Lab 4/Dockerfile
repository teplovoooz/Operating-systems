FROM python:3.12-slim

WORKDIR /app

RUN pip install --no-cache-dir Flask==3.1.2 confluent-kafka==2.12.2

COPY manager.py worker.py ./

CMD ["python", "worker.py"]
