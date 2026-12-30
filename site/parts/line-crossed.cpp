for (const Counts& now : countsIn(buffer.get())) {
    for (const auto& [line, total] : now.crossed) {
        if (total == crossed_[{now.source, line}]) continue;
        crossed_[{now.source, line}] = total;
        post("line-crossed", "camera", G_TYPE_INT, int(now.source),
             "line", G_TYPE_STRING, line.c_str(), "total", G_TYPE_INT, int(total));
    }
}
return src.push(std::move(buffer));
