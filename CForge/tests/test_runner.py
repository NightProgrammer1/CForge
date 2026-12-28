import os
import subprocess
import sys

COMPILER_BIN = "./build/CForge/cf"
TEST_DIR = "CForge/tests"

TEST_EXPECTATIONS = {
    "01_folding.c": 15,
    "fold_associative.c": 30,
    "variables.c": 30,
    "while_loop_folding.c": 10,
    "nested_loop_folding.c": 12,
    "function_call_inlining.c": 4,
    "for_loop.c": 5,
    "for_loop_folding.c": 10,
    "array_of_pointers.c": 42,
    "array_parameter.c": 21,
    "multi-dimensional_dereference.c": 35,
    "pointer_substraction.c": 15,
    "array_and_pointers.c": 188,
    "if_statements.c": 0,
    "test_for_empty_clauses.c": 10,
    "single_integer_in_while_loop.c": 10,
    "nested_loops_break_continue.c": 10,
    "unary_not_single_variable.c": 10,
    "global_variables.c": 20,
    "const_variables_array_initializer_and_pointers.c": 10,
    "switch_inside_while_statement.c": 43,
    "default_first.c": 101,
    "basic_alias_integers.c": 14,
    "chained_typedef_plus_const.c": 17,
    "pointer_typedef.c": 99,
    "sizeof_plus_side_effect.c": 10,
    "sizeof_inside_arithmetic.c": 6,
    "ternary_max.c": 3,
    "struct_offset_padding.c": 0,
    "nested_struct.c": 100,
    "global_struct.c" : 0,
    "struct_inside_array_inside_struct.c": 5,
    "pointer_struct_arrow_access.c": 0,
    "typedef_structs.c": 10,
    "struct_typedef_pointers_array.c": 55
}

GREEN = "\033[92m"
RED = "\033[91m"
RESET = "\033[0m"

def run_suite(compiler_args):
    if not os.path.exists(COMPILER_BIN):
        print(f"{RED}Error: Compiler binary '{COMPILER_BIN}' not found!{RESET}")
        sys.exit(1)

    test_files = sorted([f for f in os.listdir(TEST_DIR) if f.endswith(".c")])
    passed = 0
    failed = 0

    print("==================================================")
    print("   RUNNING COMPILER TEST SUITE (ASM & LINK)")
    if compiler_args:
        print(f"   Flags passed: {' '.join(compiler_args)}")
    print("==================================================\n")

    for file_name in test_files:
        base_name = os.path.splitext(file_name)[0]
        c_file_path = os.path.join(TEST_DIR, file_name)
        bin_out_path = os.path.join(TEST_DIR, f"{base_name}.out")
        
        try:
            # FIXED: Build the full command with binary, input, output flag, and extra flags
            cmd = [COMPILER_BIN, c_file_path, "-o", bin_out_path] + compiler_args
            comp_res = subprocess.run(cmd, capture_output=True, text=True)
            
            if comp_res.returncode != 0:
                print(f"[{RED}FAIL{RESET}] {file_name} -> Compiler failed!")
                print(f"       stderr: {comp_res.stderr.strip()}")
                failed += 1
                continue
            
            exec_res = subprocess.run([f"./{bin_out_path}"], capture_output=True, text=True)
            actual_exit = exec_res.returncode
            expected_exit = TEST_EXPECTATIONS.get(file_name, 0)

            if os.path.exists(bin_out_path):
                os.remove(bin_out_path)

            if actual_exit == expected_exit:
                print(f"[{GREEN}PASS{RESET}] {file_name:<25} (Exit code: {actual_exit})")
                passed += 1
            else:
                print(f"[{RED}FAIL{RESET}] {file_name:<25} (Expected {expected_exit}, got {actual_exit})")
                failed += 1

        except Exception as e:
            print(f"[{RED}FAIL{RESET}] {file_name} -> Test script error: {e}")
            failed += 1

    print("\n--------------------------------------------------")
    print(f"Results: {GREEN}{passed} Passed{RESET}, {RED if failed else RESET}{failed} Failed{RESET}")
    print("--------------------------------------------------")

    if failed > 0:
        sys.exit(1)

if __name__ == "__main__":
    # Directly pass all command-line arguments to the compiler suite
    compiler_args = sys.argv[1:]
    run_suite(compiler_args)