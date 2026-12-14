import hashlib
import os
import signal
import socket

from confluent_kafka import Consumer

running = True


def stop(signum, frame):
    global running
    running = False


signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)

consumer = Consumer({
    "bootstrap.servers": os.getenv("KAFKA_BOOTSTRAP", "kafka:9092"),
    "group.id": "workers",
    "auto.offset.reset": "earliest",
    "enable.auto.commit": False,
    "queued.max.messages.kbytes": 4096,
})

hostname = socket.gethostname()
consumer.subscribe(["tasks"])
print(f"Worker {hostname} started", flush=True)

try:
    while running:
        message = consumer.poll(1.0)
        if message is None:
            continue
        if message.error():
            print(message.error(), flush=True)
            continue

        data = message.value()
        result = hashlib.sha256(data).hexdigest()
        text = data.decode("utf-8", errors="replace")

        print(
            f"Worker: {hostname} | Partition: {message.partition()} | "
            f"Offset: {message.offset()} | Text: {text!r} | SHA256: {result}",
            flush=True
        )

        # Подтверждаем обработку только после вывода результата.
        consumer.commit(message=message, asynchronous=False)
finally:
    consumer.close()
