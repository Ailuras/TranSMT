"""
Logging configuration for REG-Split.

Provides custom debug levels (DEBUG0-DEBUG5) with colored output.
"""
import logging
from colorama import Fore, Style, init
from pathlib import Path


def setup_logger(level=20):
    """
    Logging levels (lower number = noisier, only shown when level threshold is low):
      DEBUG0(10): trace-level churn (per literal creation/rewrites)
      DEBUG1(11): verbose steps inside algorithms
      DEBUG2(12): rule/phase decisions and summaries
      DEBUG3(13): results (lemmas created, key outcomes)
      DEBUG4(14): high-level phase markers
      DEBUG5(15): reserved for rare top-level milestones
    """
    def normalize_level(lvl):
        if isinstance(lvl, str) and lvl.isdigit():
            lvl = int(lvl)
        if isinstance(lvl, int) and 0 <= lvl <= 5:
            return 10 + lvl
        return lvl

    resolved_level = normalize_level(level)
    logging.addLevelName(logging.DEBUG, "DEBUG0")
    for idx, lvl in enumerate(range(11, 16), start=1):
        logging.addLevelName(lvl, f"DEBUG{idx}")

    class ShortPathFormatter(logging.Formatter):
        def __init__(self, root_path, *args, **kwargs):
            super().__init__(*args, **kwargs)
            self.root_path = Path(root_path).resolve()

        def format(self, record):
            try:
                path = Path(record.pathname).resolve()
                record.shortpath = str(path.relative_to(self.root_path))
            except Exception:
                record.shortpath = Path(record.pathname).name
            return super().format(record)

    formatter = ShortPathFormatter(
        Path.cwd(),
        fmt='[%(levelname)s] %(shortpath)s:%(lineno)4d %(funcName)-18s - %(message)s'
    )
    handler = logging.StreamHandler()
    handler.setFormatter(formatter)
    logging.basicConfig(level=resolved_level, handlers=[handler], force=True)

    def make_debug(level_value, color):
        def debug_fn(self, message, *args, **kwargs):
            if self.isEnabledFor(level_value):
                colored_message = f"{color}{message}{Style.RESET_ALL}"
                self._log(level_value, colored_message, args, **kwargs, stacklevel=2)
        return debug_fn
    logging.Logger.debug0 = make_debug(logging.DEBUG, Style.DIM + Fore.WHITE)
    logging.Logger.debug1 = make_debug(11, Style.DIM + Fore.BLUE)
    logging.Logger.debug2 = make_debug(12, Style.NORMAL + Fore.GREEN)
    logging.Logger.debug3 = make_debug(13, Style.BRIGHT + Fore.CYAN)
    logging.Logger.debug4 = make_debug(14, Style.BRIGHT + Fore.MAGENTA)
    logging.Logger.debug5 = make_debug(15, Style.BRIGHT + Fore.YELLOW)

    root_logger = logging.getLogger()
    logging.debug0 = root_logger.debug0
    logging.debug1 = root_logger.debug1
    logging.debug2 = root_logger.debug2
    logging.debug3 = root_logger.debug3
    logging.debug4 = root_logger.debug4
    logging.debug5 = root_logger.debug5
    init()
