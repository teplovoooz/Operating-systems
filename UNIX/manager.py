import os

from confluent_kafka import KafkaException, Producer
from flask import Flask, jsonify, request

app = Flask(__name__)
app.config["MAX_CONTENT_LENGTH"] = 64 * 1024

producer = Producer({
    "bootstrap.servers": os.getenv("KAFKA_BOOTSTRAP", "kafka:9092"),
    "enable.idempotence": True,
    "message.timeout.ms": 10000,
})

PARTITIONS = 6
partition = 0


@app.post("/")
def send_task():
    global partition

    data = request.get_data()
    if not data:
        return jsonify(error="Empty text"), 400

    errors = []

    def delivery_report(error, message):
        if error:
            errors.append(str(error))

    try:
        producer.produce("tasks", value=data, partition=partition,
                         on_delivery=delivery_report)
        remaining = producer.flush(12)
    except (KafkaException, BufferError) as error:
        return jsonify(error=str(error)), 503

    if remaining or errors:
        return jsonify(error="Kafka delivery failed"), 503

    current = partition
    partition = (partition + 1) % PARTITIONS
    return jsonify(status="sent", partition=current)


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000, threaded=False)
