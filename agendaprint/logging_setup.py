import logging
from logging.handlers import RotatingFileHandler
from .config import DATA_DIR


def configure_logging():
    directory = DATA_DIR / 'logs'
    directory.mkdir(parents=True, exist_ok=True)
    logger = logging.getLogger('agendaprint')
    logger.setLevel(logging.DEBUG)
    if not logger.handlers:
        handler = RotatingFileHandler(directory / 'agendaprint.log', maxBytes=2_000_000,
                                      backupCount=3, encoding='utf-8')
        handler.setFormatter(logging.Formatter('%(asctime)s %(levelname)s %(message)s'))
        logger.addHandler(handler)
    return directory / 'agendaprint.log'
