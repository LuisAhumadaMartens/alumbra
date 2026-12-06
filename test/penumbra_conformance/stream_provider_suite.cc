#include "gtest/gtest.h"
#include "penumbra_conformance/conformance.h"
#include "umbra/source/scheme_registry.h"

namespace penumbra::conformance {

TEST_P(StreamProviderConformance, CatalogueRegistersWithTheSchemeRegistry) {
  Run([&] {
    const auto& port = Harness().UnderTest();
    umbra::source::SchemeRegistry registry;
    const auto status = registry.RegisterFrom(port);
    ASSERT_TRUE(status.ok()) << status;
    for (const auto& provider : port.ByteStreamProviders()) {
      ASSERT_NE(provider, nullptr);
      for (const auto& scheme : provider->Schemes()) {
        const auto* entry = registry.Find(scheme);
        ASSERT_NE(entry, nullptr) << scheme;
        EXPECT_EQ(entry->kind, umbra::source::ProviderKind::kByteStream);
        EXPECT_EQ(entry->byte_stream, provider);
      }
    }
    for (const auto& provider : port.ElementaryStreamProviders()) {
      ASSERT_NE(provider, nullptr);
      for (const auto& scheme : provider->Schemes()) {
        const auto* entry = registry.Find(scheme);
        ASSERT_NE(entry, nullptr) << scheme;
        EXPECT_EQ(entry->kind, umbra::source::ProviderKind::kElementaryStream);
        EXPECT_EQ(entry->elementary_stream, provider);
      }
    }
  });
}

}
