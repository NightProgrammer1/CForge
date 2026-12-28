#include "types.h"

#include "ASTTypes.h"


std::string Type::ToString() const {
	std::string sign_prefix = "";
	if (!is_signed && (kind == Type::Kind::Int || kind == Type::Kind::Short || kind == Type::Kind::Char)) {
		sign_prefix = "unsigned ";
	}

	switch (kind)
	{
	case Type::Kind::Char:
		return sign_prefix + "char";
	case Type::Kind::Int:
		return sign_prefix + "int";
	case Type::Kind::Long:
		return sign_prefix + "long";
	case Type::Kind::LongLong:
		return sign_prefix + "long long";
	case Type::Kind::Short:
		return sign_prefix + "short";
	case Type::Kind::Bool:
		return "bool";
	case Type::Kind::Float:
		return "float";
	case Type::Kind::Double:
		return "double";
	case Type::Kind::Void:
		return "void";
	case Type::Kind::Pointer:
		if (element.base_type)
			return element.ToString() + "*";
		return "void*";
	case Type::Kind::Array:
		if (element.base_type)
			return element.ToString() + "[" + std::to_string(array_size) + "]";
		return "unknown[]";
	case Type::Kind::Struct:
		if (struct_decl)
		{
			return "Struct " + struct_decl->name;
		}
	}
	return "unknown";
}


size_t Type::Size() const
{
	switch (kind)
	{
	case Type::Kind::Char:
		return 1;
	case Type::Kind::Short:
		return 2;
	case Type::Kind::Int:
		return 4;
	case Type::Kind::Bool:
		return 1;
	case Type::Kind::Float:
		return 4;
	case Type::Kind::Long:
	case Type::Kind::LongLong:
	case Type::Kind::Double:
	case Type::Kind::Pointer:
		return 8;
	case Type::Kind::Array:
		return array_size * element.Size();
	case Type::Kind::Void:
		return 0;
	case Type::Kind::Struct:
		if (auto decl = struct_decl) return decl->size;
	default:
		std::cerr << "Unknown base_type encountered in size calculation." << std::endl;
		exit(EXIT_FAILURE);
	}
}
size_t TypeInfo::CalculateSizeInBytes(const QualifiedType& qt)
{
	if (!qt.base_type) return 0;
	switch (qt.base_type->kind)
	{
	case Type::Kind::Char:
		return 1;
	case Type::Kind::Short:
		return 2;
	case Type::Kind::Int:
		return 4;
	case Type::Kind::Bool:
		return 1;
	case Type::Kind::Float:
		return 4;
	case Type::Kind::Long:
	case Type::Kind::LongLong:
	case Type::Kind::Double:
	case Type::Kind::Pointer:
		return 8;
	case Type::Kind::Array:
		return qt.base_type->array_size * CalculateSizeInBytes(qt.base_type->element);
	case Type::Kind::Void:
		return 0;
	case Type::Kind::Struct:
		if (qt.base_type->struct_decl) return qt.base_type->struct_decl->size;
	default:
		std::cerr << "Unknown base_type encountered in size calculation." << std::endl;
		exit(EXIT_FAILURE);
	}
}

std::string TypeInfo::TypeToString(const QualifiedType& qt)
{
	if (!qt.base_type) { return "Invalid base_type"; }

	std::string prefix = "";
	if (qt.mod.is_const) prefix += "const ";
	if (qt.mod.is_volatile) prefix += "volatile ";

	switch (qt.base_type->kind)
	{
	case Type::Kind::Char:
		return prefix + "char";
	case Type::Kind::Short:
		return prefix + "short";
	case Type::Kind::Int:
		return prefix + "int";
	case Type::Kind::Long:
		return prefix + "long";
	case Type::Kind::LongLong:
		return prefix + "long long";
	case Type::Kind::Bool:
		return prefix + "bool";
	case Type::Kind::Float:
		return prefix + "float";
	case Type::Kind::Double:
		return prefix + "double";
	case Type::Kind::Void:
		return prefix + "void";
	case Type::Kind::Pointer:
		if (qt.base_type->element.base_type)
			return prefix + TypeToString(qt.base_type->element) + "*";
		return prefix + "void*";
	case Type::Kind::Array:
		if (qt.base_type->element.base_type)
			return prefix + TypeToString(qt.base_type->element) +
				"[" + std::to_string(qt.base_type->array_size) + "]";
	case Type::Kind::Struct:
		if (qt.base_type->struct_decl) return "Custom type: " + qt.base_type->struct_decl->name;
	}

	return prefix + "unknown";
}


size_t TypeInfo::GetTypeAlignment(const QualifiedType& qt)
{
	if (!qt.base_type) return 0;
	switch (qt.base_type->kind)
	{
	case Type::Kind::Char:
		return 1;
	case Type::Kind::Short:
		return 2;
	case Type::Kind::Int:
		return alignof(int);
	case Type::Kind::Bool:
		return 1;
	case Type::Kind::Float:
		return 4;
	case Type::Kind::Long:
	case Type::Kind::LongLong:
	case Type::Kind::Double:
	case Type::Kind::Array:
		return 8;
	case Type::Kind::Pointer:
		return 8;
	case Type::Kind::Void:
		return 0;
	case Type::Kind::Struct:
		if (auto decl = qt.base_type->struct_decl) return decl->align;
	default:
		std::cerr << "Unknown base_type encountered in alignment calculation." << std::endl;
		exit(EXIT_FAILURE);
	}
}
