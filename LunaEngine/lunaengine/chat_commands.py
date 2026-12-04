"""Account-bound, single-reply commands over an inherited private pipe."""
import json


def serve(plugin, metadata, control, report):
    schema = plugin.create_settings()
    if not isinstance(schema, list) or len(schema) > 64:
        raise ValueError("Invalid settings schema")
    encoded = json.dumps(schema, ensure_ascii=True).encode()
    if len(encoded) > 32768:
        raise ValueError("Settings schema exceeds limit")
    report(b"READY " + encoded)
    while line := control.readline(65537):
        if len(line) > 65536 or not line.endswith(b"\n"):
            raise ValueError("Invalid command frame")
        event = json.loads(line)
        text = event["command"]
        if not text.split() or text.split()[0].lower() not in metadata["__commands__"]:
            raise ValueError("Unregistered command")
        try:
            plugin._notice = lambda message: report(b"NOTICE " + " ".join(str(message).split())[:100].encode())
            plugin._command_settings = event["settings"]
            result = plugin.handle_chat_command(text)
            payload = json.dumps({**result, "id": event["id"]}, ensure_ascii=True, allow_nan=False).encode()
            if len(payload) > 2900000:
                raise ValueError("Command result exceeds limit")
        except Exception:
            plugin.logger.error("Chat command failed")
            payload = json.dumps({"error": True, "id": event["id"]}).encode()
        finally:
            del plugin._notice
        report(b"RESULT " + payload)
