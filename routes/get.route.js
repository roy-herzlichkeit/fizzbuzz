import { Router } from "express";
import { getUrl } from "../controllers/get.contoller.js"

const router = Router();

router.get("/:id", getUrl);

export { router };