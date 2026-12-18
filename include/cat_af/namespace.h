/// @file namespace.h
/// @brief How cat-af opens its namespace: `cat_af`, inside it catenae's check level's, and around
/// what holds a transform, catenae's FFT back ends'.
//
// Copyright 2026 Timothy Place
//
// cat-af's names are in an inline namespace named for the check level catenae was built at
// (CATENAE_CHECKS_NAMESPACE, `boundary` or `audit`), as catenae's own are: an object of cat-af's
// built at one level then does not link into an image built at the other, even where a function
// takes and returns no type of catenae's. What of it holds one of catenae's transforms, or answers
// by one, is in a second, named for catenae's FFT back ends (CATENAE_FFT_NAMESPACE), as catenae's
// transforms are, so that it does not link into an image built for other back ends. catenae's
// macros that open its namespaces are catenae's; the two words are anyone's.

#ifndef CAT_AF_NAMESPACE_H
#define CAT_AF_NAMESPACE_H

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/namespace.h"

/// @namespace cat_af
/// Everything cat-af declares.

/// Opens cat-af's namespace: `cat_af`, and inside it the inline namespace of the check level.
#define CAT_AF_BEGIN_NAMESPACE                                                                                         \
    namespace cat_af {                                                                                                 \
        inline namespace CATENAE_CHECKS_NAMESPACE {

/// Closes what CAT_AF_BEGIN_NAMESPACE opened.
#define CAT_AF_END_NAMESPACE                                                                                           \
    }                                                                                                                  \
    }

/// Inside cat-af's namespace, or its `detail`, opens the inline namespace of catenae's FFT back
/// ends, around what holds a transform or answers by one.
#define CAT_AF_BEGIN_FFT_NAMESPACE inline namespace CATENAE_FFT_NAMESPACE {
/// Closes what CAT_AF_BEGIN_FFT_NAMESPACE opened.
#define CAT_AF_END_FFT_NAMESPACE }

namespace cat_af {

    // catenae's | is found by argument-dependent lookup only for a type with a catenae type among
    // its bases or arguments; with this, two of cat-af's stages join whatever their bases.
    using catenae::operator|;

} // namespace cat_af


CAT_AF_BEGIN_NAMESPACE


namespace detail {

    /// Whether this build checks at the audit level: what an audit check's work is held behind
    /// where its condition costs more than the check itself.
    inline constexpr bool k_audit_level = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT;

} // namespace detail


CAT_AF_END_NAMESPACE

#endif // CAT_AF_NAMESPACE_H
