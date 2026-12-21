const route = "/retrocam-os/arm64/stable/version";
const key = "retrocam-os/arm64/stable/version";
const validVersion = /^(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})$/;

export default {
    async fetch(request, env) {
        if (new URL(request.url).pathname !== route) return new Response("Not found", { status: 404 });
        if (request.method !== "GET") return new Response("Method not allowed", {
            status: 405, headers: { Allow: "GET" },
        });

        const object = await env.RETROCAM_RELEASES.get(key);
        if (!object) return new Response("No release published", { status: 404 });
        if (object.size > 32) return new Response("Invalid published version", { status: 503 });
        const version = (await object.text()).replace(/[\r\n]+$/, "");
        if (!validVersion.test(version)) return new Response("Invalid published version", { status: 503 });
        return new Response(version + "\n", {
            headers: { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store" },
        });
    },
};
