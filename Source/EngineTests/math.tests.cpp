#include "CppUnitTest.h"

#include <hlsl++.h>
#include "Engine/core/Math.h"
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// Helpers to convert hlslpp types to string
namespace Microsoft {
namespace VisualStudio {
namespace CppUnitTestFramework {

template <>
std::wstring ToString(const hlslpp::float4x4 &q) {
	wchar_t buffer[256];
	swprintf_s(buffer, L"[ [%f,%f,%f,%f], [%f,%f,%f,%f], [%f,%f,%f,%f], [%f,%f,%f,%f] ]",
			float(q._m00), float(q._m01), float(q._m02), float(q._m03),
			float(q._m10), float(q._m11), float(q._m12), float(q._m13),
			float(q._m20), float(q._m21), float(q._m22), float(q._m23),
			float(q._m30), float(q._m31), float(q._m32), float(q._m33));
	return buffer;
}

}
}
}

namespace EngineTests {
	using hlslpp::float4x4;
	using hlslpp::float3x3;
	TEST_CLASS(hlslpp_helpers_tests) {


	public:
		TEST_METHOD(verify_hlslpp_multiplication) {
			// 
			float4x4 result4x4;
			{
				auto t = float4x4::translation({ 100.0f, 0.0f, 0.0f});
				auto mirror = float4x4::scale(-1.0f, 1.0f, 1.0f);

				result4x4 = hlslpp::mul(mirror, t);
			}

			float3x3 result3x3;
			{
				auto t = float3x3::translation({ 100.0f, 0.0f});
				auto mirror = float3x3::scale(-1.0f, 1.0f);

				result3x3 = hlslpp::mul(mirror, t);
			}

			Assert::AreEqual<float>(result3x3._31, result4x4._41);
		};




	};

}