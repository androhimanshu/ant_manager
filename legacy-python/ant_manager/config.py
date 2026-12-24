"""Persistent settings stored in ~/.config/ant_manager/config.json."""
from __future__ import annotations

import json
import os
from dataclasses import asdict, dataclass, fields

PATH = os.path.join(os.environ.get("XDG_CONFIG_HOME", os.path.expanduser("~/.config")),
                    "ant_manager", "config.json")


@dataclass
class Config:
    host: str = "0.0.0.0"
    port: int = 8765
    api_key: str = ""
    cycle_delay: float = 3.0
    poll_interval: int = 4
    sound: bool = True
    autostart_server: bool = True

    @classmethod
    def load(cls) -> "Config":
        try:
            with open(PATH) as f:
                data = json.load(f)
            names = {f.name for f in fields(cls)}
            return cls(**{k: v for k, v in data.items() if k in names})
        except (OSError, ValueError, TypeError):
            return cls()

    def save(self) -> None:
        os.makedirs(os.path.dirname(PATH), exist_ok=True)
        with open(PATH, "w") as f:
            json.dump(asdict(self), f, indent=2)
