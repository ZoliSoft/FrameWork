#!/usr/bin/env python3
"""FrameWork lightweight user daemon entry point."""
import asyncio
import logging
from framework.server import FrameWork

if __name__ == '__main__':
    logging.basicConfig(level=logging.INFO, format='[FrameWork] %(asctime)s %(levelname)s %(message)s')
    asyncio.run(FrameWork().run())
