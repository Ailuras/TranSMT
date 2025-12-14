#!/usr/bin/env python3
"""
REG-Split: SMT regex preprocessing tool.

CLI entry point for processing SMT2 files with regex constraints.
"""
import argparse
from regsplit import setup_logger, SMTProcessor


def main():
    """Main entry point for REG-Split."""
    parser = argparse.ArgumentParser(description='Process SMT2 files with regex preprocessing')
    parser.add_argument('input_file', help='Input SMT2 file')
    parser.add_argument('output_file', nargs='?', help='Output file (optional)')
    parser.add_argument('-l', '--level', default=3, help='Logging level: 0-5 map to DEBUG0-DEBUG5 (default: 3)', type=int)
    parser.add_argument('-t', '--tree', action='store_true', help='Enable tree-style output format')
    parser.add_argument('--stats', action='store_true', help='Print statistics about the formula size and operations')
    parser.add_argument('--no-expand-union', action='store_true', help='Disable aggressive union expansion in Kleene star')
    args = parser.parse_args()
    setup_logger(args.level)
    SMTProcessor(tree=args.tree, stats=args.stats, no_expand_union=args.no_expand_union).process_file(args.input_file, args.output_file)


if __name__ == '__main__':
    main()
