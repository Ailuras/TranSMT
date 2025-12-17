chmod +x solvers/cvc5/bin/cvc5
chmod +x solvers/cvc5/run.sh
chmod +x solvers/z3/bin/z3
chmod +x solvers/z3/run.sh

# 配置cvc5-trace
mkdir -p /home/hanrui/StrCvc5/solvers/cvc5-trace/lib
find /home/hanrui/StrCvc5/solvers/cvc5-trace -path "*/lib/*" -prune -o -name "*.so*" -exec mv {} /home/hanrui/StrCvc5/solvers/cvc5-trace/lib/ \;


python experiments/analysis_preprocess.py --input-excel charts/Norn.xlsx --input-log results/preprocess/Norn-preprocess.log --output-file charts/Norn_updated.xlsx

bash experiments/bench_preprocess.sh \
    --input-dir Norn \
    --process-script scripts/preprocess.py \
    --output-dir Norn-preprocessed \
    --log-dir results/preprocess \
    --log-file Norn-preprocess.log \
    --excel-dir charts \
    --excel-file Norn.xlsx

# 基本用法（不处理 Excel）
bash experiments/bench_solve.sh \
    --input-dir Norn \
    --output-dir results \
    --task cvc5 \
    --solver cvc5 \
    --timeout 10 \
    --parallel 2

# 完整用法（包含 Excel 处理）
bash experiments/bench_solve.sh \
    --input-dir Norn \
    --output-dir results \
    --task cvc5 \
    --solver cvc5 \
    --timeout 10 \
    --parallel 2 \
    --excel-dir charts \
    --excel-file Norn.xlsx

python experiments/analysis_solve.py \
    --input-excel charts/Norn.xlsx \
    --log-dir results/cvc5 results/cvc5-preprocess \
    --output-file charts/Norn_updated.xlsx

python scripts/preprocess_0321.py test/test.smt2 test/after.smt2

./trace.sh 1 0 test/after.smt2

nohup ./scripts/batch/batch.sh -s z3 -i benchmarks/2015-Norn -o results/Norn/z3 -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s cvc5 -i benchmarks/2015-Norn -o results/Norn/cvc5 -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s ostrich -i benchmarks/2015-Norn -o results/Norn/ostrich -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s z3-noodler -i benchmarks/2015-Norn -o results/Norn/z3-noodler -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s z3-noodler-mocha -i benchmarks/2015-Norn -o results/Norn/z3-noodler-mocha -g 10 -j 40 &

python3 scripts/report/aggregate.py results/Norn --output charts/Norn.xlsx
python3 scripts/collect/collect.py charts/Norn.xlsx --result TIMEOUT --solvers z3+cvc5 --output test/Timeout --flatten
python3 scripts/convert/convert.py test/2015-Norn test/2015-Norn-Converted
python3 scripts/convert/convert.py analysis/descent_cases/benchmarks/2015-Norn/ChunkSplit analysis/descent_cases/benchmarks/2015-Norn/ChunkSplit-Converted
python3 scripts/convert/convert.py analysis/descent_cases/benchmarks/2015-Norn/ab analysis/descent_cases/benchmarks/2015-Norn/ab-Converted
python3 scripts/convert/convert.py analysis/descent_cases/benchmarks/2015-Norn/HammingDistance analysis/descent_cases/benchmarks/2015-Norn/HammingDistance-Converted

python3 scripts/convert/convert.py benchmarks/2015-Norn benchmarks_REG/2015-Norn
nohup ./scripts/batch/batch.sh -s z3 -i benchmarks_REG/2015-Norn -o results/Norn-REG-C++/z3 -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s cvc5 -i benchmarks_REG/2015-Norn -o results/Norn-REG-C++/cvc5 -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s ostrich -i benchmarks_REG/2015-Norn -o results/Norn-REG-C++/ostrich -g 10 -j 10 &
nohup ./scripts/batch/batch.sh -s z3-noodler -i benchmarks_REG/2015-Norn -o results/Norn-REG-C++/z3-noodler -g 10 -j 10 &

python3 scripts/report/aggregate.py results/Norn-REG-C++ --output charts/Norn-REG-C++.xlsx
python3 scripts/compare/compare.py charts/Norn.xlsx charts/Norn-REG-C++.xlsx --output charts/Norn-compare-C++.xlsx
python3 scripts/collect/collect_compare.py charts/Norn-compare-C++.xlsx --output test/Norn-REG-C++ --flatten

python3 scripts/check/check.py test/Norn/2015-Norn+ab+norn-benchmark-10.smt2

python3 scripts/convert/convert.py test/Norn test/REG
nohup ./scripts/batch/batch.sh -s z3 -i test/REG -o results/Test-REG/z3 -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s cvc5 -i test/REG -o results/Test-REG/cvc5 -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s ostrich -i test/REG -o results/Test-REG/ostrich -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s z3-noodler -i test/REG -o results/Test-REG/z3-noodler -g 10 -j 10 -t 10 &

nohup ./scripts/batch/batch.sh -s z3 -i test/Norn -o results/Test-Norn/z3 -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s cvc5 -i test/Norn -o results/Test-Norn/cvc5 -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s ostrich -i test/Norn -o results/Test-Norn/ostrich -g 10 -j 10 -t 10 &
nohup ./scripts/batch/batch.sh -s z3-noodler -i test/Norn -o results/Test-Norn/z3-noodler -g 10 -j 10 -t 10 &

python3 scripts/report/aggregate.py results/Test-Norn --output charts/Test-Norn.xlsx
python3 scripts/report/aggregate.py results/Test-REG --output charts/Test-REG.xlsx
python3 scripts/compare/compare.py charts/Test-Norn.xlsx charts/Test-REG.xlsx --soft --output charts/Test-compare.xlsx
python3 scripts/collect/collect_compare.py charts/Test-compare.xlsx --filter --output test/Norn