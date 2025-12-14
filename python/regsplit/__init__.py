"""
REG-Split: SMT regex preprocessing package.

This package provides tools for preprocessing SMT2 files with regex constraints.
"""
from .logging_config import setup_logger
from .smt_processor import SMTProcessor
from .parser import Parser
from .info_manager import InfoManager
from .lemma_generator import LemmaGenerator
from .data_structures import SMTVar, SMTClause, ExpressionTree, SMTLemma, SMTLit
from .rewrite_processor import RewriteProcessor
from .regex_processor import RegexProcessor
from .bool_processor import BoolProcessor
from .arithmetic_processor import ArithmeticProcessor

__all__ = [
    'setup_logger',
    'SMTProcessor',
    'Parser',
    'InfoManager',
    'LemmaGenerator',
    'SMTVar',
    'SMTClause',
    'ExpressionTree',
    'SMTLemma',
    'SMTLit',
    'RewriteProcessor',
    'RegexProcessor',
    'BoolProcessor',
    'ArithmeticProcessor',
]
