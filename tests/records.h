#pragma once

namespace records {

inline constexpr const char *clocks =
    R"({"type":"journal-article","title":"Time, clocks, and the ordering of events in a distributed system",
"author":[{"given":"Leslie","family":"Lamport"}],"published":{"date-parts":[[1978,7]]},"container-title":"Communications of the ACM",
"volume":"21","issue":"7","page":"558-565","publisher":"ACM","DOI":"10.1145/359545.359563"})";

inline constexpr const char *titleSearch = R"({"message":{"items":[
{"type":"journal-article","title":["Language Primitives and Type Discipline for Structured Communication-Based Programming Revisited: Two Systems for Higher-Order Session Communication"],"DOI":"10.1/a"},
{"type":"book-chapter","title":["Language primitives and type discipline for structured communication-based programming"],"author":[{"given":"Kohei","family":"Honda"},{"name":"The Group"}],
"issued":{"date-parts":[[1998]]},"container-title":["Lecture Notes in Computer Science","Programming Languages and Systems"],"page":"122-138","publisher":"Springer","DOI":"10.1007/bfb0053567"},
{"type":"reference-entry","title":["language"],"issued":{"date-parts":[[null]]}}]}})";

inline constexpr const char *preprintFeed =
    R"(<feed xmlns="http://www.w3.org/2005/Atom" xmlns:arxiv="http://arxiv.org/schemas/atom"><title>arXiv Query</title><id>x</id>
<entry><id>http://arxiv.org/abs/1706.03762v7</id><title>Attention Is All
 You Need</title><published>2017-06-12T17:57:34Z</published><arxiv:primary_category term="cs.CL"/><author><name>Ashish Vaswani</name></author><author><name>Noam Shazeer</name></author></entry></feed>)";

inline constexpr const char *bookRecord =
    R"({"ISBN:0262162091":{"title":"Types and Programming Languages","authors":[{"name":"Benjamin C. Pierce"}],"publishers":[{"name":"The MIT Press"}],"publish_date":"February 1, 2002"}})";

} // namespace records
