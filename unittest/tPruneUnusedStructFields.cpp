#include "PruneUnusedStructFields.h"

#include "llvm/AsmParser/Parser.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/SourceMgr.h"

#include <gtest/gtest.h>

using namespace llvm;

namespace {

// cmake --build build && ./build/tPruneUnusedStructFields

Impl::StructInfo makeStructInfo(bool aCandidate, std::initializer_list<bool> aBits) {
	Impl::StructInfo info;
	info.fCandidate = aCandidate;
	SmallBitVector fields(aBits.size());
	unsigned int i{0};
	for (bool bit: aBits) {
		fields[i++] = bit;
	}
	info.fFields = fields;
	return info;
}

void testTransform(std::string& aInput, const Impl::StructInfo& aInfo) {
	LLVMContext ctx;
	SMDiagnostic err;
	auto module = parseAssemblyString(aInput, err, ctx);

	ASSERT_TRUE(module) << err.getMessage().str();

	Impl::PruneUnusedStructFieldsImpl xform;
	xform.doit(*module);

	auto *info = xform.getInfo(StructType::getTypeByName(ctx, "struct.Point"));
	ASSERT_NE(info, nullptr);
	EXPECT_EQ(info->fCandidate, aInfo.fCandidate);
	EXPECT_TRUE(info->fFields == aInfo.fFields);
}

} // namespace

////////////////////////////////////////////////////////////////////////////////

TEST(PruneUnusedStructFields, AddressEscape) {
	std::string input = R"(
        %struct.Point = type { i32, i32, i32 }
        @saved = global ptr null
        define void @save(ptr %p) {
            %f = getelementptr inbounds %struct.Point, ptr %p, i32 0, i32 2
            store ptr %f, ptr @saved
            ret void
        }
    )";

	Impl::StructInfo info = makeStructInfo(true, {false, false, true});
	testTransform(input, info);
}

TEST(PruneUnusedStructFields, GEP_with_one_operand) {
	std::string input = R"(
%struct.Point = type { i32, i32, i32 }
define ptr @next(ptr %0) {
  %2 = getelementptr inbounds %struct.Point, ptr %0, i64 1
  ret ptr %2
}
)";

	Impl::StructInfo info = makeStructInfo(false, {false, false, false});
	testTransform(input, info);
}

// A struct used by a global variable is not a candidate. The read of field 0
// has no GEP, so its bit stays unset.
TEST(PruneUnusedStructFields, GlobalStruct) {
	std::string input = R"(
%struct.Point = type { i32, i32, i32 }
@g = global %struct.Point zeroinitializer
define i32 @get_x() {
  %1 = load i32, ptr @g
  ret i32 %1
}
)";

	Impl::StructInfo info = makeStructInfo(false, {false, false, false});
	testTransform(input, info);
}

// Point is nested inside Outer, so Point is not a candidate.
TEST(PruneUnusedStructFields, NestedStruct) {
	std::string input = R"(
%struct.Point = type { i32, i32, i32 }
%struct.Outer = type { i32, %struct.Point }
define ptr @get_id(ptr %p) {
  %1 = getelementptr inbounds %struct.Outer, ptr %p, i32 0, i32 0
  ret ptr %1
}
)";

	Impl::StructInfo info = makeStructInfo(false, {false, false, false});
	testTransform(input, info);
}

// A plain store into a field does not make the field used.
TEST(PruneUnusedStructFields, PlainWrite) {
	std::string input = R"(
%struct.Point = type { i32, i32, i32 }
define void @set_unused(ptr %p) {
  %1 = getelementptr inbounds %struct.Point, ptr %p, i32 0, i32 2
  store i32 7, ptr %1
  ret void
}
)";

	Impl::StructInfo info = makeStructInfo(true, {false, false, false});
	testTransform(input, info);
}
