#pragma once
#include "BasicBlockBuilder.h"



class ConstantPropagation {

public:

	ConstantPropagation(CFGProgram& program) : program(program) {}

private:


	CFGProgram& program;
};
