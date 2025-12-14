"""
SMT processor for REG-Split.

Main orchestrator class that coordinates the processing of SMT files.
"""
import logging
from .parser import Parser
from .info_manager import InfoManager
from .lemma_generator import LemmaGenerator


class SMTProcessor:
    """Main processor for SMT files with regex preprocessing."""
    
    def __init__(self, tree=False, stats=False, no_expand_union=False):
        self.stats_enabled = stats
        self.info_manager = InfoManager(no_expand_union=no_expand_union)
        self.lemma_generator = LemmaGenerator(self.info_manager)
        self.tree = tree
        Parser.set_tree_format(tree)
    
    def get_lemmas(self):
        logging.debug4(f"Begin get_lemmas_split")
        for index in range(len(self.info_manager.literals)):
            lit = self.info_manager.literals[index]
            self.lemma_generator.get_lemmas_split(lit)
        logging.debug4(f"Begin get_lemmas_length")
        for index in range(len(self.info_manager.literals)):
            lit = self.info_manager.literals[index]
            if not lit.origin:
                self.lemma_generator.get_lemmas_length(lit)
        logging.debug4(f"Begin rewrite_lemmas")
        is_sat = self.lemma_generator.rewrite_lemmas(self.info_manager.clauses, self.info_manager.lemmas)
        if is_sat == 'UNSAT':
            return is_sat
        logging.debug4(f"Begin get_lemmas_var")
        for index in range(len(self.info_manager.vars)):
            var = self.info_manager.vars[index]
            self.lemma_generator.get_lemmas_var(var)
        logging.debug4(f"Begin get_lemmas_var_tmp")
        for index in range(len(self.info_manager.tmp_vars)):
            tmp_var = self.info_manager.tmp_vars[index]
            self.lemma_generator.get_lemmas_var(tmp_var)
        is_sat = self.lemma_generator.rewrite_lemmas(self.info_manager.clauses, self.info_manager.lemmas)
        return is_sat
    
    def process_file(self, input_file, output_file=None):
        with open(input_file, 'r') as f:
            lines = f.readlines()
            for line in lines:
                self.info_manager.process_line(line)
        self.info_manager.update_info()

        initial_lits = len(self.info_manager.literals)
        initial_clauses = len(self.info_manager.clauses)

        is_sat = self.get_lemmas()
        print(is_sat)

        if self.stats_enabled:
            final_lits = len(self.info_manager.literals)
            final_lemmas = len(self.info_manager.lemmas)
            print("-" * 40)
            print(f"Statistics for {input_file}")
            print(f"Initial Literals: {initial_lits}")
            print(f"Initial Clauses:  {initial_clauses}")
            print(f"Final Literals:   {final_lits}")
            print(f"Generated Lemmas: {final_lemmas}")
            print(f"Expansion Factor: {final_lits / initial_lits if initial_lits else 0:.2f}x")
            print("-" * 40)

        def format_comment(label, index, raw):
            if not raw:
                return None
            text = raw.strip()
            if text.startswith(';'):
                text = text[1:].strip()
            if not text or text.lower() == 'none':
                return None
            return f"; [{label}{index}] {text}"

        outputs = []
        outputs.extend(self.info_manager.preamble)
        outputs.append("")
        for var in self.info_manager.vars:
            var_smt2 = var.get_smt2()
            if var_smt2:
                outputs.append(var_smt2)
        for tmp_var in self.info_manager.tmp_vars:
            tmp_var_smt2 = tmp_var.get_smt2()
            if tmp_var_smt2:
                outputs.append(tmp_var_smt2)
        outputs.append("")
        for clause in self.info_manager.clauses:
            clause_smt2 = clause.get_smt2()
            if clause_smt2:
                outputs.append(clause_smt2)
            comment = format_comment('C', clause.index + 1, str(clause))
            if comment:
                outputs.append(comment)
        outputs.append("")
        for lemma in self.info_manager.lemmas:
            lemma_smt2 = lemma.get_smt2()
            if lemma_smt2:
                outputs.append(lemma_smt2)
            comment = format_comment('L', lemma.index + 1, str(lemma))
            if comment:
                outputs.append(comment)
        outputs.extend(self.info_manager.postamble)
        out = output_file if output_file else input_file
        with open(out, 'w') as f:
            for o in outputs:
                f.write(o + '\n')
